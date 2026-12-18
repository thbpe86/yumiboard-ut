#include "predictor.h"
#include "dictionary.h"
#include "userdict.h"

#include <QSet>
#include <QtMath>
#include <algorithm>
#include <queue>

namespace {

// All trie nodes whose path spells `prefix` ignoring case.
QVector<quint32> prefixNodes(const Dictionary &dict, const QString &prefix)
{
    QVector<quint32> cur{Dictionary::root()};
    for (quint32 cp : codePoints(prefix)) {
        QVector<quint32> next;
        const quint32 lo = QChar::toLower(cp), up = QChar::toUpper(cp);
        for (quint32 n : qAsConst(cur)) {
            if (quint32 c = dict.child(n, lo))
                next.append(c);
            if (up != lo) {
                if (quint32 c = dict.child(n, up))
                    next.append(c);
            }
        }
        cur = next;
        if (cur.isEmpty())
            break;
    }
    return cur;
}

bool isAllUpper(const QString &s)
{
    bool anyLetter = false;
    for (const QChar c : s) {
        if (c.isLetter()) {
            anyLetter = true;
            if (!c.isUpper())
                return false;
        }
    }
    return anyLetter;
}

} // namespace

QString Predictor::applyCase(const QString &word, const QString &typed)
{
    if (typed.isEmpty() || word.isEmpty())
        return word;
    if (typed.size() > 1 && isAllUpper(typed))
        return word.toUpper();
    if (typed.at(0).isUpper() && word.at(0).isLower())
        return word.at(0).toUpper() + word.mid(1);
    return word;
}

double Predictor::substitutionCost(quint32 a, quint32 b) const
{
    if (a == b)
        return 0.0;
    const int ka = m_map.keyFor(a), kb = m_map.keyFor(b);
    if (ka >= 0 && kb >= 0 && ka != kb) {
        const QPointF d = m_map.centers[ka] - m_map.centers[kb];
        const double w = qMax(1.0, m_map.keySize.width()), h = qMax(1.0, m_map.keySize.height());
        const double dist = std::sqrt((d.x() / w) * (d.x() / w) + (d.y() / h) * (d.y() / h));
        if (dist <= 1.2)
            return m_params.neighbourCost;
    }
    return 1.0;
}

QVector<Suggestion> Predictor::completions(const QString &prefix, const Dictionary &dict, int max) const
{
    QVector<Suggestion> out;
    if (!dict.isValid() || prefix.isEmpty())
        return out;
    const int prefixLen = codePoints(prefix).size();
    struct Item {
        int priority;
        quint32 node;
        bool word;
        bool operator<(const Item &o) const { return priority < o.priority; }
    };
    std::priority_queue<Item> heap;
    for (quint32 n : prefixNodes(dict, prefix))
        heap.push({dict.node(n).maxFreq, n, false});

    QSet<QString> seen;
    int expanded = 0;
    while (!heap.empty() && out.size() < max && expanded < 20000) {
        const Item it = heap.top();
        heap.pop();
        const tkd::Node &n = dict.node(it.node);
        if (it.word) {
            const QString w = dict.wordAt(it.node);
            if (!seen.contains(w)) {
                seen.insert(w);
                const int extra = codePoints(w).size() - prefixLen;
                Suggestion s;
                s.word = w;
                s.kind = extra == 0 ? Suggestion::Verbatim : Suggestion::Completion;
                s.score = m_params.freqWeight * n.freq / 32.0 - m_params.completionPenalty * extra;
                out.append(s);
            }
            continue;
        }
        ++expanded;
        if (n.freq)
            heap.push({n.freq, it.node, true});
        for (quint32 c = n.firstChild; c < n.firstChild + n.childCount; ++c)
            heap.push({dict.node(c).maxFreq, c, false});
    }
    return out;
}

QVector<Suggestion> Predictor::corrections(const QString &typed, const Dictionary &dict, double maxDist) const
{
    QVector<Suggestion> out;
    if (!dict.isValid() || typed.isEmpty())
        return out;
    QVector<quint32> t;
    for (quint32 cp : codePoints(typed)) {
        if (quint32 f = foldChar(cp))
            t.append(f);
    }
    const int m = t.size();
    if (m == 0)
        return out;

    // Iterative DFS keeping one DP row per depth (Damerau-Levenshtein with
    // keyboard-aware substitution costs). Rows are stored flat.
    struct Frame {
        quint32 node;
        int depth;   // number of folded letters consumed from the dictionary word
        quint32 prevChar;
    };
    QVector<double> rows;           // (depth+1) * (m+1)
    QVector<quint32> chars;         // folded char at each depth
    rows.resize(m + 1);
    rows[0] = 0;
    for (int j = 1; j <= m; ++j)
        rows[j] = m_params.firstLetterIndelCost + (j - 1) * m_params.indelCost;

    // Rows live at index depth*(m+1). Work is processed depth-first (LIFO), so
    // a node's row is only overwritten after its whole subtree is done, while
    // the ancestors' rows stay intact.
    QVector<QPair<Frame, quint32>> work; // (parent frame, child node)
    const tkd::Node &root = dict.node(Dictionary::root());
    for (quint32 c = root.firstChild; c < root.firstChild + root.childCount; ++c)
        work.append({{Dictionary::root(), 0, 0}, c});

    int visited = 0;
    while (!work.isEmpty() && visited < 200000) {
        const auto item = work.takeLast();
        const Frame parent = item.first;
        const quint32 nodeIdx = item.second;
        const tkd::Node &node = dict.node(nodeIdx);
        ++visited;
        const quint32 f = foldChar(node.ch);
        int depth = parent.depth;
        if (f != 0) {
            depth = parent.depth + 1;
            if (depth > m + int(maxDist) + 1)
                continue;
            if (rows.size() < (depth + 1) * (m + 1))
                rows.resize((depth + 1) * (m + 1));
            if (chars.size() < depth + 1)
                chars.resize(depth + 1);
            chars[depth] = f;
            double *prev = rows.data() + (depth - 1) * (m + 1);
            double *cur = rows.data() + depth * (m + 1);
            cur[0] = prev[0] + m_params.firstLetterIndelCost; // a letter missing before the first typed one
            double rowMin = cur[0];
            for (int j = 1; j <= m; ++j) {
                // prev[j]: the dictionary has a letter the user did not type;
                // cur[j-1]: the user typed a letter the word does not have.
                // Errors on the first letter are rare, repeated letters are common.
                const double ins = (depth > 1 && chars[depth - 1] == f) ? m_params.doubleLetterCost : m_params.indelCost;
                double del = (j > 1 && t[j - 1] == t[j - 2]) ? m_params.doubleLetterCost : m_params.indelCost;
                if (j == 1)
                    del = m_params.firstLetterIndelCost; // the typed first letter is spurious
                double v = qMin(prev[j] + ins, cur[j - 1] + del);
                v = qMin(v, prev[j - 1] + substitutionCost(t[j - 1], f));
                if (depth > 1 && j > 1 && t[j - 1] == chars[depth - 1] && t[j - 2] == f) {
                    const double *pp = rows.data() + (depth - 2) * (m + 1);
                    v = qMin(v, pp[j - 2] + m_params.transposeCost);
                }
                cur[j] = v;
                rowMin = qMin(rowMin, v);
            }
            if (rowMin > maxDist)
                continue;
        }
        const double dist = rows[depth * (m + 1) + m];
        if (node.freq && dist <= maxDist && depth > 0) {
            Suggestion s;
            s.word = dict.wordAt(nodeIdx);
            s.kind = s.word.compare(typed, Qt::CaseInsensitive) == 0 ? Suggestion::Verbatim : Suggestion::Correction;
            s.score = m_params.freqWeight * node.freq / 32.0 - m_params.distPenalty * dist;
            out.append(s);
        }
        const Frame self{nodeIdx, depth, f};
        for (quint32 c = node.firstChild; c < node.firstChild + node.childCount; ++c)
            work.append({self, c});
    }
    std::sort(out.begin(), out.end(), [](const Suggestion &a, const Suggestion &b) {
        return a.score > b.score;
    });
    return out;
}

QVector<Suggestion> Predictor::nextWords(const QString &prevWord, const Dictionary &dict, int max) const
{
    QVector<Suggestion> out;
    if (!dict.isValid() || prevWord.isEmpty())
        return out;
    quint32 prev = dict.find(prevWord);
    if (!prev)
        prev = dict.find(prevWord.toLower());
    if (!prev)
        return out;
    for (const auto &b : dict.bigramsFrom(prev)) {
        Suggestion s;
        s.word = dict.wordAt(b.first);
        s.kind = Suggestion::NextWord;
        // bigram "f" in AOSP lists is a small rank; mix with unigram frequency
        s.score = dict.node(b.first).freq / 32.0 + b.second * 0.25;
        out.append(s);
    }
    std::sort(out.begin(), out.end(), [](const Suggestion &a, const Suggestion &b) {
        return a.score > b.score;
    });
    if (out.size() > max)
        out.resize(max);
    return out;
}

PredictionResult Predictor::predict(const QString &typed, const QString &prevWord,
                                    const Dictionary &dict, const UserDictionary *user,
                                    int maxResults, int autocorrectLevel) const
{
    PredictionResult r;
    if (typed.isEmpty()) {
        r.suggestions = nextWords(prevWord, dict, maxResults);
        return r;
    }

    const int len = codePoints(typed).size();
    QString canonical;
    const int knownFreq = dict.frequency(typed, &canonical);
    const bool userKnown = user && user->contains(typed);
    r.typedIsKnown = knownFreq > 0 || userKnown;

    const double maxDist = len <= 2 ? 0.6 : (len <= 4 ? 1.0 : (len <= 7 ? 1.6 : 2.2));
    QVector<Suggestion> all = completions(typed, dict, maxResults + 4);
    all += corrections(typed, dict, maxDist);

    if (user) {
        const QString lower = typed.toLower();
        const auto entries = user->entries();
        for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
            if (it.key().toLower().startsWith(lower)) {
                Suggestion s;
                s.word = it.key();
                s.kind = it.key().size() == typed.size() ? Suggestion::Verbatim : Suggestion::Completion;
                s.score = UserDictionary::frequencyForCount(it.value()) / 32.0
                          - m_params.completionPenalty * (it.key().size() - typed.size());
                all.append(s);
            }
        }
    }

    // Prefer the previous word's bigram successors.
    if (!prevWord.isEmpty()) {
        quint32 prev = dict.find(prevWord);
        if (!prev)
            prev = dict.find(prevWord.toLower());
        if (prev) {
            for (Suggestion &s : all) {
                if (quint32 n = dict.find(s.word)) {
                    if (dict.bigramFrequency(prev, n) > 0)
                        s.score += 1.0;
                }
            }
        }
    }

    std::sort(all.begin(), all.end(), [](const Suggestion &a, const Suggestion &b) {
        return a.score > b.score;
    });
    QSet<QString> seen;
    const QString typedLower = typed.toLower();
    for (const Suggestion &s0 : qAsConst(all)) {
        Suggestion s = s0;
        s.word = applyCase(s.word, typed);
        const QString key = s.word.toLower();
        if (seen.contains(key))
            continue;
        seen.insert(key);
        if (key == typedLower)
            s.kind = Suggestion::Verbatim;
        r.suggestions.append(s);
        if (r.suggestions.size() >= maxResults)
            break;
    }

    // Autocorrect: only when the typed word is unknown and a correction is
    // clearly the intended word.
    if (autocorrectLevel > 0 && !r.typedIsKnown && len >= 2) {
        const double threshold = autocorrectLevel >= 2 ? 0.3 : 0.9;
        for (const Suggestion &s : qAsConst(r.suggestions)) {
            if (s.kind == Suggestion::Verbatim)
                continue;
            if (s.kind == Suggestion::Completion && autocorrectLevel < 2)
                continue;
            if (s.score >= threshold) {
                r.autocorrect = s.word;
            }
            break;
        }
    }
    return r;
}
