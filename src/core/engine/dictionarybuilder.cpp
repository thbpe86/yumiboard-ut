#include "dictionarybuilder.h"
#include "dictionary.h"

#include <QFile>
#include <QIODevice>
#include <QSaveFile>
#include <QTextStream>
#include <QtMath>

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>

void DictionaryBuilder::addWord(const QString &word, int freq)
{
    const QString w = word.trimmed();
    if (w.isEmpty() || w.size() > m_opts.maxWordLength)
        return;
    freq = qBound(1, freq, 255);
    if (freq < m_opts.minFrequency)
        return;
    auto it = m_words.find(w);
    if (it == m_words.end())
        m_words.insert(w, freq);
    else if (it.value() < freq)
        it.value() = freq;
}

void DictionaryBuilder::addBigram(const QString &prev, const QString &next, int freq)
{
    if (prev.isEmpty() || next.isEmpty())
        return;
    m_bigrams.append({prev, next, qBound(1, freq, 255)});
}

// "key=value,key=value" with values that never contain commas in practice.
static QHash<QString, QString> parseAttrs(const QString &line)
{
    QHash<QString, QString> out;
    const QStringList parts = line.trimmed().split(QLatin1Char(','));
    for (const QString &p : parts) {
        const int eq = p.indexOf(QLatin1Char('='));
        if (eq > 0)
            out.insert(p.left(eq).trimmed(), p.mid(eq + 1));
    }
    return out;
}

bool DictionaryBuilder::parseCombined(QIODevice *in, QString *error)
{
    QTextStream ts(in);
    ts.setCodec("UTF-8");
    QString currentWord;
    bool currentKept = false;
    int lineNo = 0;
    while (!ts.atEnd()) {
        const QString raw = ts.readLine();
        ++lineNo;
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1String("dictionary="))) {
            const auto attrs = parseAttrs(line);
            if (m_locale.isEmpty())
                m_locale = attrs.value(QStringLiteral("locale"));
            continue;
        }
        if (line.startsWith(QLatin1String("word="))) {
            const auto attrs = parseAttrs(line);
            currentWord = attrs.value(QStringLiteral("word"));
            const int f = attrs.value(QStringLiteral("f")).toInt();
            currentKept = !currentWord.isEmpty();
            if (m_opts.skipOffensive && attrs.value(QStringLiteral("possibly_offensive")) == QLatin1String("true"))
                currentKept = false;
            if (m_opts.skipNotAWord && attrs.value(QStringLiteral("not_a_word")) == QLatin1String("true"))
                currentKept = false;
            if (f <= 0)
                currentKept = false;
            if (currentKept)
                addWord(currentWord, f);
            continue;
        }
        if (line.startsWith(QLatin1String("bigram="))) {
            if (!currentKept)
                continue;
            const auto attrs = parseAttrs(line);
            addBigram(currentWord, attrs.value(QStringLiteral("bigram")),
                      attrs.value(QStringLiteral("f")).toInt());
            continue;
        }
        if (line.startsWith(QLatin1String("shortcut=")))
            continue;
        if (error)
            *error = QStringLiteral("line %1: unrecognised entry").arg(lineNo);
        // Unknown attributes are tolerated: keep going.
    }
    return true;
}

bool DictionaryBuilder::parsePlain(QIODevice *in, QString *error)
{
    Q_UNUSED(error)
    QTextStream ts(in);
    ts.setCodec("UTF-8");
    struct Raw { QString word; double count; };
    QVector<Raw> raws;
    double maxCount = 0;
    bool anyCount = false;
    while (!ts.atEnd()) {
        const QString line = ts.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const QStringList parts = line.split(QRegExp(QStringLiteral("[\\t ]+")), Qt::SkipEmptyParts);
        Raw r{parts.at(0), -1};
        if (parts.size() > 1) {
            bool ok = false;
            r.count = parts.at(1).toDouble(&ok);
            if (!ok)
                r.count = -1;
            else
                anyCount = true;
        }
        maxCount = qMax(maxCount, r.count);
        raws.append(r);
    }
    for (const Raw &r : qAsConst(raws)) {
        int f = 128;
        if (anyCount && r.count > 0 && maxCount > 1) {
            // log scale onto 1..255
            f = 1 + int(254.0 * qLn(r.count) / qLn(maxCount) + 0.5);
        } else if (anyCount && r.count >= 0) {
            f = 1;
        }
        addWord(r.word, f);
    }
    return true;
}

bool DictionaryBuilder::parse(QIODevice *in, QString *error)
{
    const QByteArray head = in->peek(256);
    if (head.startsWith("dictionary=") || head.contains("\n word=") || head.startsWith(" word="))
        return parseCombined(in, error);
    return parsePlain(in, error);
}

namespace {

struct BuildNode {
    quint32 ch = 0;
    int freq = 0;
    std::map<quint32, std::unique_ptr<BuildNode>> children;
    quint32 index = 0;
};

} // namespace

QByteArray DictionaryBuilder::build() const
{
    QHash<QString, int> words = m_words;
    if (m_opts.maxWords > 0 && words.size() > m_opts.maxWords) {
        QVector<QPair<int, QString>> byFreq;
        byFreq.reserve(words.size());
        for (auto it = words.cbegin(); it != words.cend(); ++it)
            byFreq.append({it.value(), it.key()});
        std::sort(byFreq.begin(), byFreq.end(), [](const auto &a, const auto &b) {
            return a.first != b.first ? a.first > b.first : a.second < b.second;
        });
        words.clear();
        for (int i = 0; i < m_opts.maxWords; ++i)
            words.insert(byFreq[i].second, byFreq[i].first);
    }

    BuildNode root;
    for (auto it = words.cbegin(); it != words.cend(); ++it) {
        BuildNode *n = &root;
        for (quint32 cp : codePoints(it.key())) {
            auto &slot = n->children[cp];
            if (!slot) {
                slot = std::make_unique<BuildNode>();
                slot->ch = cp;
            }
            n = slot.get();
        }
        n->freq = qMax(n->freq, it.value());
    }

    // Breadth-first numbering so that siblings are contiguous.
    QVector<BuildNode *> order{&root};
    QVector<quint32> parents{0};
    for (int i = 0; i < order.size(); ++i) {
        BuildNode *n = order[i];
        n->index = quint32(i);
        for (auto &c : n->children) {
            order.append(c.second.get());
            parents.append(quint32(i));
        }
    }

    QVector<tkd::Node> nodes(order.size());
    for (int i = 0; i < order.size(); ++i) {
        const BuildNode *n = order[i];
        tkd::Node &out = nodes[i];
        out.ch = n->ch;
        out.parent = parents[i];
        out.childCount = quint16(n->children.size());
        out.firstChild = n->children.empty() ? 0 : n->children.begin()->second->index;
        out.freq = quint8(n->freq);
        out.maxFreq = quint8(n->freq);
    }
    // maxFreq bottom-up (children always have higher indices than parents).
    for (int i = nodes.size() - 1; i > 0; --i) {
        tkd::Node &p = nodes[int(nodes[i].parent)];
        p.maxFreq = qMax(p.maxFreq, nodes[i].maxFreq);
    }

    // Resolve bigrams to terminal node indices.
    auto terminal = [&](const QString &w) -> quint32 {
        const BuildNode *n = &root;
        for (quint32 cp : codePoints(w)) {
            auto it = n->children.find(cp);
            if (it == n->children.end())
                return 0;
            n = it->second.get();
        }
        return n->freq ? n->index : 0;
    };
    QVector<tkd::Bigram> bigrams;
    bigrams.reserve(m_bigrams.size());
    for (const PendingBigram &b : m_bigrams) {
        const quint32 p = terminal(b.prev), n = terminal(b.next);
        if (!p || !n)
            continue;
        tkd::Bigram out{};
        out.prev = p;
        out.next = n;
        out.freq = quint8(b.freq);
        bigrams.append(out);
    }
    std::sort(bigrams.begin(), bigrams.end(), [](const tkd::Bigram &a, const tkd::Bigram &b) {
        return a.prev != b.prev ? a.prev < b.prev : a.next < b.next;
    });
    bigrams.erase(std::unique(bigrams.begin(), bigrams.end(),
                              [](const tkd::Bigram &a, const tkd::Bigram &b) {
                                  return a.prev == b.prev && a.next == b.next;
                              }),
                  bigrams.end());

    tkd::Header h{};
    std::memcpy(h.magic, tkd::Magic, 4);
    h.version = tkd::Version;
    h.nodeCount = quint32(nodes.size());
    h.wordCount = quint32(words.size());
    h.nodesOffset = sizeof(tkd::Header);
    h.bigramCount = quint32(bigrams.size());
    h.bigramsOffset = h.nodesOffset + h.nodeCount * sizeof(tkd::Node);
    const QByteArray loc = m_locale.toLatin1().left(sizeof(h.locale) - 1);
    std::memcpy(h.locale, loc.constData(), size_t(loc.size()));

    QByteArray out;
    out.reserve(int(h.bigramsOffset + h.bigramCount * sizeof(tkd::Bigram)));
    out.append(reinterpret_cast<const char *>(&h), sizeof h);
    out.append(reinterpret_cast<const char *>(nodes.constData()), int(nodes.size() * sizeof(tkd::Node)));
    out.append(reinterpret_cast<const char *>(bigrams.constData()), int(bigrams.size() * sizeof(tkd::Bigram)));
    return out;
}

bool DictionaryBuilder::write(const QString &path, QString *error) const
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(build());
    if (!f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}
