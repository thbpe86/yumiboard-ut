#include "swipedecoder.h"
#include "dictionary.h"
#include "userdict.h"

#include <QSet>
#include <QtMath>
#include <algorithm>

namespace {

// Contiguous stretch of path points that lie within the hit radius of a key.
struct Pass {
    int first;     // first path index inside the radius
    int last;      // last path index inside the radius
    float minDist; // closest approach (key units)
};

struct Ctx {
    QVector<QPointF> dense;            // densified path (normalised key units)
    QVector<QVector<Pass>> passes;     // per key index
    QVector<QPointF> sampled;          // resampled path for template matching
    QVector<QPointF> centers;          // normalised key centres
    QVector<QPointF> corners;          // sharp turns of the path (excluding its ends)
};

inline double ndist(const QPointF &a, const QPointF &b)
{
    const double dx = a.x() - b.x(), dy = a.y() - b.y();
    return std::sqrt(dx * dx + dy * dy);
}

// Distance from p to the segment ab.
inline double segDist(const QPointF &p, const QPointF &a, const QPointF &b)
{
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    if (len2 < 1e-12)
        return ndist(p, a);
    const QPointF ap = p - a;
    const double t = qBound(0.0, (ap.x() * ab.x() + ap.y() * ab.y()) / len2, 1.0);
    return ndist(p, a + ab * t);
}

// Sharp turns of a densified path: points where the direction over a window
// of +-`win` samples changes by more than `minAngle` degrees (local maxima only).
QVector<QPointF> findCorners(const QVector<QPointF> &dense, int win, double minAngle)
{
    QVector<QPointF> out;
    const int n = dense.size();
    if (n < 2 * win + 1)
        return out;
    QVector<double> turn(n, 0.0);
    for (int i = win; i < n - win; ++i) {
        const QPointF a = dense[i] - dense[i - win];
        const QPointF b = dense[i + win] - dense[i];
        const double la = std::hypot(a.x(), a.y()), lb = std::hypot(b.x(), b.y());
        if (la < 0.3 || lb < 0.3)
            continue; // finger nearly stationary: no reliable direction
        const double c = qBound(-1.0, (a.x() * b.x() + a.y() * b.y()) / (la * lb), 1.0);
        turn[i] = qRadiansToDegrees(std::acos(c));
    }
    for (int i = win; i < n - win; ++i) {
        if (turn[i] < minAngle)
            continue;
        // keep the peak of each run of high turn values
        int j = i;
        int best = i;
        while (j < n - win && turn[j] >= minAngle) {
            if (turn[j] > turn[best])
                best = j;
            ++j;
        }
        out.append(dense[best]);
        i = j;
    }
    return out;
}

// First pass of `key` that is still reachable from path index `pos`.
inline const Pass *nextPass(const QVector<Pass> &passes, int pos)
{
    for (const Pass &p : passes) {
        if (p.last >= pos)
            return &p;
    }
    return nullptr;
}

} // namespace

int SwipeKeyMap::keyFor(quint32 cp) const
{
    const quint32 lower = QChar::toLower(cp);
    auto it = keyOf.constFind(lower);
    if (it != keyOf.cend())
        return it.value();
    const quint32 f = foldChar(cp);
    if (!f)
        return Ignored;
    return keyOf.value(f, NotOnKeyboard);
}

void SwipeKeyMap::add(quint32 cp, int key)
{
    const quint32 lower = QChar::toLower(cp);
    if (!keyOf.contains(lower))
        keyOf.insert(lower, key);
}

void SwipeDecoder::setKeyMap(const SwipeKeyMap &map)
{
    m_map = map;
}

QVector<QPointF> SwipeDecoder::resample(const QVector<QPointF> &pts, int n)
{
    QVector<QPointF> out;
    if (pts.isEmpty() || n <= 0)
        return out;
    out.reserve(n);
    double total = 0;
    for (int i = 1; i < pts.size(); ++i)
        total += ndist(pts[i - 1], pts[i]);
    if (total <= 1e-9 || n == 1) {
        out.fill(pts.first(), n);
        return out;
    }
    const double step = total / (n - 1);
    out.append(pts.first());
    double carried = 0; // distance travelled since the last emitted sample
    QPointF prev = pts.first();
    int i = 1;
    while (i < pts.size() && out.size() < n - 1) {
        const QPointF cur = pts[i];
        const double seg = ndist(prev, cur);
        if (carried + seg >= step && seg > 0) {
            const double t = (step - carried) / seg;
            const QPointF q = prev + (cur - prev) * t;
            out.append(q);
            prev = q;
            carried = 0;
        } else {
            carried += seg;
            prev = cur;
            ++i;
        }
    }
    while (out.size() < n)
        out.append(pts.last());
    return out;
}

QVector<QPointF> SwipeDecoder::templatePath(const QString &word) const
{
    QVector<QPointF> pts;
    int lastKey = -1;
    for (quint32 cp : codePoints(word)) {
        const int k = m_map.keyFor(cp);
        if (k == SwipeKeyMap::Ignored)
            continue;
        if (k < 0)
            return {};
        if (k == lastKey)
            continue;
        pts.append(m_map.centers[k]);
        lastKey = k;
    }
    return pts;
}

QVector<SwipeCandidate> SwipeDecoder::decode(const QVector<QPointF> &rawPath,
                                             const Dictionary &dict,
                                             const UserDictionary *user,
                                             quint32 prevWordNode,
                                             int maxResults) const
{
    QVector<SwipeCandidate> results;
    if (rawPath.size() < 2 || m_map.isEmpty() || !dict.isValid())
        return results;

    const double kw = qMax(1.0, m_map.keySize.width());
    const double kh = qMax(1.0, m_map.keySize.height());
    auto norm = [&](const QPointF &p) { return QPointF(p.x() / kw, p.y() / kh); };

    Ctx ctx;
    ctx.centers.reserve(m_map.centers.size());
    for (const QPointF &c : m_map.centers)
        ctx.centers.append(norm(c));

    // Densify the path so that no key can be skipped between two samples.
    const double maxStep = 0.2;
    ctx.dense.append(norm(rawPath.first()));
    for (int i = 1; i < rawPath.size(); ++i) {
        const QPointF a = ctx.dense.last();
        const QPointF b = norm(rawPath[i]);
        const double d = ndist(a, b);
        if (d < 1e-6)
            continue;
        const int steps = int(std::ceil(d / maxStep));
        for (int s = 1; s <= steps; ++s)
            ctx.dense.append(a + (b - a) * (double(s) / steps));
    }
    if (ctx.dense.size() < 2)
        ctx.dense.append(ctx.dense.first());
    const int lastIdx = ctx.dense.size() - 1;

    // Per-key passes.
    const double r = m_params.hitRadius;
    ctx.passes.resize(ctx.centers.size());
    for (int k = 0; k < ctx.centers.size(); ++k) {
        QVector<Pass> &ps = ctx.passes[k];
        bool inside = false;
        for (int i = 0; i <= lastIdx; ++i) {
            const double d = ndist(ctx.dense[i], ctx.centers[k]);
            if (d <= r) {
                if (!inside) {
                    ps.append({i, i, float(d)});
                    inside = true;
                } else {
                    ps.last().last = i;
                    ps.last().minDist = qMin(ps.last().minDist, float(d));
                }
            } else {
                inside = false;
            }
        }
    }
    ctx.sampled = resample(ctx.dense, m_params.samples);
    ctx.corners = findCorners(ctx.dense, 3, m_params.cornerAngle);
    const QPointF startPt = ctx.dense.first();
    const QPointF endPt = ctx.dense.last();

    // Score a word whose letters (as key indices) are known to be feasible.
    auto scoreWord = [&](const QVector<int> &keys, double grazeSum, int freq, double bonus) -> double {
        QVector<QPointF> tpl;
        tpl.reserve(keys.size());
        int last = -1;
        for (int k : keys) {
            if (k != last)
                tpl.append(ctx.centers[k]);
            last = k;
        }
        const QVector<QPointF> t = resample(tpl, m_params.samples);
        double loc = 0;
        for (int i = 0; i < t.size(); ++i)
            loc += ndist(t[i], ctx.sampled[i]);
        loc /= t.size();
        const double graze = grazeSum / qMax(1, keys.size());
        const double s2 = 2.0 * m_params.sigmaLoc * m_params.sigmaLoc;
        const double dStart = ndist(ctx.centers[keys.first()], startPt);
        const double dEnd = ndist(ctx.centers[keys.last()], endPt);
        // Every deliberate corner of the path should lie on the word's template.
        double corner = 0;
        for (const QPointF &c : qAsConst(ctx.corners)) {
            double best = tpl.size() == 1 ? ndist(c, tpl.first()) : 1e9;
            for (int i = 0; i + 1 < tpl.size(); ++i)
                best = qMin(best, segDist(c, tpl[i], tpl[i + 1]));
            const double miss = qMax(0.0, best - m_params.cornerSlack);
            corner += miss * miss;
        }
        return -(loc * loc) / s2
               - m_params.cornerWeight * corner
               - m_params.grazeWeight * graze * graze
               - m_params.endpointWeight * (dStart * dStart + dEnd * dEnd)
               + m_params.freqWeight * double(freq) / 32.0
               + bonus;
    };

    struct Scored { QString word; double score; };
    QVector<Scored> scored;

    // ---- Trie walk ---------------------------------------------------------
    struct Frame {
        quint32 node;
        int pos;          // earliest path index usable by the next letter
        float graze;      // sum of closest approaches so far
        int depth;
        int lastKey;
    };
    QVector<Frame> stack;
    stack.reserve(256);
    auto keysOf = [&](const QString &w) {
        QVector<int> keys;
        for (quint32 cp : codePoints(w)) {
            const int k = m_map.keyFor(cp);
            if (k >= 0)
                keys.append(k);
        }
        return keys;
    };

    stack.append({Dictionary::root(), 0, 0.f, 0, -1});
    int survivors = 0;
    while (!stack.isEmpty() && survivors < m_params.maxCandidates) {
        const Frame fr = stack.takeLast();
        const tkd::Node &n = dict.node(fr.node);

        if (fr.depth > 0 && n.freq > 0 && fr.lastKey >= 0
            && ndist(ctx.centers[fr.lastKey], endPt) <= m_params.endRadius) {
            ++survivors;
            const QString word = dict.wordAt(fr.node);
            double bonus = 0;
            if (prevWordNode && dict.bigramFrequency(prevWordNode, fr.node) > 0)
                bonus = m_params.bigramWeight;
            const double s = scoreWord(keysOf(word), fr.graze, n.freq, bonus);
            scored.append({word, s});
        }
        if (fr.depth >= m_params.maxWordLength)
            continue;

        for (quint32 c = n.firstChild; c < n.firstChild + n.childCount; ++c) {
            const int k = m_map.keyFor(dict.node(c).ch);
            if (k == SwipeKeyMap::Ignored) {
                // Apostrophes etc. are not swiped; carry the state through.
                stack.append({c, fr.pos, fr.graze, fr.depth + 1, fr.lastKey});
                continue;
            }
            if (k < 0)
                continue;
            if (fr.lastKey < 0) {
                // First letter: must be close to where the finger went down.
                const double d = ndist(ctx.centers[k], startPt);
                if (d > m_params.startRadius)
                    continue;
                stack.append({c, 0, float(d), fr.depth + 1, k});
                continue;
            }
            if (k == fr.lastKey) {
                // Double letter: same key again, no extra path needed.
                stack.append({c, fr.pos, fr.graze, fr.depth + 1, k});
                continue;
            }
            const Pass *p = nextPass(ctx.passes[k], fr.pos);
            if (!p)
                continue;
            stack.append({c, qMax(fr.pos, p->first), fr.graze + p->minDist, fr.depth + 1, k});
        }
    }

    // ---- User dictionary words --------------------------------------------
    if (user) {
        const auto entries = user->entries();
        for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
            const QString &w = it.key();
            QVector<int> keys;
            int pos = 0, lastKey = -1;
            float graze = 0;
            bool ok = true;
            for (quint32 cp : codePoints(w)) {
                const int k = m_map.keyFor(cp);
                if (k == SwipeKeyMap::Ignored)
                    continue;
                if (k < 0) { ok = false; break; }
                if (lastKey < 0) {
                    const double d = ndist(ctx.centers[k], startPt);
                    if (d > m_params.startRadius) { ok = false; break; }
                    graze += float(d);
                } else if (k != lastKey) {
                    const Pass *p = nextPass(ctx.passes[k], pos);
                    if (!p) { ok = false; break; }
                    pos = qMax(pos, p->first);
                    graze += p->minDist;
                }
                keys.append(k);
                lastKey = k;
            }
            if (!ok || keys.isEmpty() || ndist(ctx.centers[lastKey], endPt) > m_params.endRadius)
                continue;
            const int freq = UserDictionary::frequencyForCount(it.value());
            scored.append({w, scoreWord(keys, graze, freq, 0)});
        }
    }

    // ---- Rank + dedupe (case-insensitively) ---------------------------------
    std::sort(scored.begin(), scored.end(), [](const Scored &a, const Scored &b) {
        return a.score > b.score;
    });
    QSet<QString> seen;
    for (const Scored &s : qAsConst(scored)) {
        const QString key = s.word.toLower();
        if (seen.contains(key))
            continue;
        seen.insert(key);
        results.append({s.word, s.score});
        if (results.size() >= maxResults)
            break;
    }
    Q_UNUSED(lastIdx)
    return results;
}
