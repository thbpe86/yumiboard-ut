#include "dictionary.h"

#include <QHash>
#include <QMutex>
#include <cstring>

static_assert(Q_BYTE_ORDER == Q_LITTLE_ENDIAN, "the .tkd format is little endian");

Dictionary::~Dictionary()
{
    close();
}

void Dictionary::close()
{
    if (m_base && m_file.isOpen())
        m_file.unmap(const_cast<uchar *>(m_base));
    m_file.close();
    m_data.clear();
    m_base = nullptr;
    m_nodes = nullptr;
    m_bigrams = nullptr;
    m_nodeCount = m_wordCount = m_bigramCount = 0;
    m_locale.clear();
}

bool Dictionary::open(const QString &path, QString *error)
{
    close();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = m_file.errorString();
        return false;
    }
    const qint64 size = m_file.size();
    uchar *p = m_file.map(0, size);
    if (!p) {
        if (error)
            *error = QStringLiteral("mmap failed: ") + m_file.errorString();
        m_file.close();
        return false;
    }
    if (!attach(p, size, error)) {
        m_file.unmap(p);
        m_file.close();
        m_base = nullptr;
        return false;
    }
    return true;
}

bool Dictionary::openData(const QByteArray &data, QString *error)
{
    close();
    m_data = data;
    if (!attach(reinterpret_cast<const uchar *>(m_data.constData()), m_data.size(), error)) {
        m_data.clear();
        return false;
    }
    return true;
}

bool Dictionary::attach(const uchar *base, qint64 size, QString *error)
{
    auto fail = [&](const char *msg) {
        if (error)
            *error = QString::fromLatin1(msg);
        m_nodes = nullptr;
        return false;
    };
    if (size < qint64(sizeof(tkd::Header)))
        return fail("file too small");
    tkd::Header h;
    std::memcpy(&h, base, sizeof h);
    if (std::memcmp(h.magic, tkd::Magic, 4) != 0)
        return fail("not a .tkd dictionary");
    if (h.version != tkd::Version)
        return fail("unsupported dictionary version");
    if (h.nodeCount == 0
        || quint64(h.nodesOffset) + quint64(h.nodeCount) * sizeof(tkd::Node) > quint64(size)
        || quint64(h.bigramsOffset) + quint64(h.bigramCount) * sizeof(tkd::Bigram) > quint64(size))
        return fail("truncated dictionary");

    m_base = base;
    m_nodes = reinterpret_cast<const tkd::Node *>(base + h.nodesOffset);
    m_bigrams = h.bigramCount ? reinterpret_cast<const tkd::Bigram *>(base + h.bigramsOffset) : nullptr;
    m_nodeCount = h.nodeCount;
    m_wordCount = h.wordCount;
    m_bigramCount = h.bigramCount;
    m_locale = QString::fromLatin1(h.locale, int(strnlen(h.locale, sizeof h.locale)));

    // Cheap structural validation of child ranges so corrupt files cannot make
    // the readers walk out of bounds.
    for (quint32 i = 0; i < m_nodeCount; ++i) {
        const tkd::Node &n = m_nodes[i];
        if (n.childCount && (n.firstChild == 0 || quint64(n.firstChild) + n.childCount > m_nodeCount))
            return fail("corrupt node table");
        if (n.parent >= m_nodeCount)
            return fail("corrupt parent link");
    }
    for (quint32 i = 0; i < m_bigramCount; ++i) {
        if (m_bigrams[i].prev >= m_nodeCount || m_bigrams[i].next >= m_nodeCount)
            return fail("corrupt bigram table");
    }
    return true;
}

quint32 Dictionary::child(quint32 n, quint32 ch) const
{
    const tkd::Node &p = m_nodes[n];
    quint32 lo = p.firstChild, hi = p.firstChild + p.childCount;
    while (lo < hi) {
        const quint32 mid = (lo + hi) / 2;
        const quint32 c = m_nodes[mid].ch;
        if (c == ch)
            return mid;
        if (c < ch)
            lo = mid + 1;
        else
            hi = mid;
    }
    return 0;
}

quint32 Dictionary::find(const QString &word) const
{
    if (!isValid() || word.isEmpty())
        return 0;
    quint32 n = root();
    for (quint32 cp : codePoints(word)) {
        n = child(n, cp);
        if (!n)
            return 0;
    }
    return m_nodes[n].freq ? n : 0;
}

int Dictionary::frequency(const QString &word, QString *canonical) const
{
    if (!isValid() || word.isEmpty())
        return 0;
    const QVector<quint32> cps = codePoints(word);
    // Explore the (few) case variants: each position may match lower or upper.
    int best = 0;
    quint32 bestNode = 0;
    struct Item { quint32 node; int pos; };
    QVector<Item> stack{{root(), 0}};
    while (!stack.isEmpty()) {
        const Item it = stack.takeLast();
        if (it.pos == cps.size()) {
            const int f = m_nodes[it.node].freq;
            if (f > best) {
                best = f;
                bestNode = it.node;
            }
            continue;
        }
        const quint32 cp = cps[it.pos];
        const quint32 lower = QChar::toLower(cp);
        const quint32 upper = QChar::toUpper(cp);
        if (quint32 c = child(it.node, lower))
            stack.append({c, it.pos + 1});
        if (upper != lower) {
            if (quint32 c = child(it.node, upper))
                stack.append({c, it.pos + 1});
        }
        if (cp != lower && cp != upper) {
            if (quint32 c = child(it.node, cp))
                stack.append({c, it.pos + 1});
        }
    }
    if (canonical && bestNode)
        *canonical = wordAt(bestNode);
    return best;
}

QString Dictionary::wordAt(quint32 n) const
{
    QVector<uint> rev;
    while (n != root() && n < m_nodeCount) {
        rev.append(m_nodes[n].ch);
        n = m_nodes[n].parent;
        if (rev.size() > 64)
            break;
    }
    QString out;
    for (int i = rev.size() - 1; i >= 0; --i) {
        const uint cp = rev[i];
        if (QChar::requiresSurrogates(cp)) {
            out.append(QChar(QChar::highSurrogate(cp)));
            out.append(QChar(QChar::lowSurrogate(cp)));
        } else {
            out.append(QChar(cp));
        }
    }
    return out;
}

int Dictionary::bigramFrequency(quint32 prev, quint32 next) const
{
    if (!m_bigrams)
        return 0;
    quint32 lo = 0, hi = m_bigramCount;
    while (lo < hi) {
        const quint32 mid = (lo + hi) / 2;
        const tkd::Bigram &b = m_bigrams[mid];
        if (b.prev < prev || (b.prev == prev && b.next < next))
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo < m_bigramCount && m_bigrams[lo].prev == prev && m_bigrams[lo].next == next)
        return m_bigrams[lo].freq;
    return 0;
}

QVector<QPair<quint32, int>> Dictionary::bigramsFrom(quint32 prev) const
{
    QVector<QPair<quint32, int>> out;
    if (!m_bigrams)
        return out;
    quint32 lo = 0, hi = m_bigramCount;
    while (lo < hi) {
        const quint32 mid = (lo + hi) / 2;
        if (m_bigrams[mid].prev < prev)
            lo = mid + 1;
        else
            hi = mid;
    }
    for (quint32 i = lo; i < m_bigramCount && m_bigrams[i].prev == prev; ++i)
        out.append({m_bigrams[i].next, m_bigrams[i].freq});
    return out;
}

QVector<quint32> codePoints(const QString &s)
{
    QVector<quint32> out;
    out.reserve(s.size());
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate()) {
            out.append(QChar::surrogateToUcs4(c, s.at(i + 1)));
            ++i;
        } else {
            out.append(c.unicode());
        }
    }
    return out;
}

quint32 foldChar(quint32 ch)
{
    if (ch < 128) {
        if (ch >= 'A' && ch <= 'Z')
            return ch + 32;
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))
            return ch;
        return 0; // punctuation such as ' and - is not typed while swiping
    }
    static QHash<quint32, quint32> cache;
    static QBasicMutex mutex;
    {
        QMutexLocker lock(&mutex);
        auto it = cache.constFind(ch);
        if (it != cache.cend())
            return it.value();
    }
    quint32 lower = QChar::toLower(ch);
    quint32 result = lower;
    if (QChar::category(lower) == QChar::Punctuation_Dash
        || QChar::category(lower) == QChar::Punctuation_Other
        || QChar::category(lower) == QChar::Punctuation_InitialQuote
        || QChar::category(lower) == QChar::Punctuation_FinalQuote) {
        result = 0;
    } else if (lower < 0x10000) {
        // Canonical decomposition: take the base letter (é = e + ´).
        const QString d = QChar(char16_t(lower)).decomposition();
        if (!d.isEmpty() && QChar(char16_t(lower)).decompositionTag() == QChar::Canonical)
            result = foldChar(d.at(0).unicode());
    }
    QMutexLocker lock(&mutex);
    cache.insert(ch, result);
    return result;
}

QString foldWord(const QString &w)
{
    QString out;
    out.reserve(w.size());
    for (quint32 cp : codePoints(w)) {
        const quint32 f = foldChar(cp);
        if (!f)
            continue;
        if (QChar::requiresSurrogates(f)) {
            out.append(QChar(QChar::highSurrogate(f)));
            out.append(QChar(QChar::lowSurrogate(f)));
        } else {
            out.append(QChar(f));
        }
    }
    return out;
}
