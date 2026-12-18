#pragma once

#include <QHash>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QVector>

class Dictionary;
class UserDictionary;

// Geometry the decoder needs: where each (folded) letter lives on screen.
struct SwipeKeyMap {
    // Lower-case code point -> key index. Characters with their own key
    // (й, ñ, ä on layouts that have them) map to that key; everything else is
    // looked up by its folded base letter (é -> e).
    QHash<quint32, int> keyOf;
    QVector<QPointF> centers;   // key index -> center (item px)
    QSizeF keySize;             // typical letter key size (item px)

    enum : int { NotOnKeyboard = -1, Ignored = -2 };
    // Key for a character of a dictionary word: key index, NotOnKeyboard,
    // or Ignored (apostrophes/hyphens that are not swiped).
    int keyFor(quint32 cp) const;
    // Register a key's character (lower-cased) without overriding earlier ones.
    void add(quint32 cp, int key);

    bool isEmpty() const { return centers.isEmpty(); }
};

struct SwipeCandidate {
    QString word;
    double score = 0;  // higher is better (log-probability like)
};

// Gesture ("swipe") typing decoder, SHARK2-style:
//
//  1. Candidate generation – walk the dictionary trie and keep only prefixes
//     whose letters are passed by the path *in order* (each key must come
//     within a radius of some path point at or after the previous letter's
//     point). The first letter must be near the start, the last near the end.
//  2. Scoring – compare the user's path with the ideal polyline through the
//     word's key centres (location channel, resampled to N points), add a
//     penalty for letters the path only grazes, and combine with the word's
//     unigram frequency and an optional bigram bonus.
//
// The decoder is pure and synchronous; Engine runs it on a worker thread.
class SwipeDecoder
{
public:
    struct Params {
        int samples = 40;            // N points for template matching
        double hitRadius = 0.95;     // in key widths: letter must be this close to the path
        double startRadius = 1.25;   // first letter vs. path start
        double endRadius = 1.25;     // last letter vs. path end
        double sigmaLoc = 0.42;      // in key widths
        double freqWeight = 1.25;    // weight of ln-frequency
        double grazeWeight = 2.2;    // penalty weight for poorly hit letters
        double bigramWeight = 1.2;
        double endpointWeight = 2.0; // first/last key vs. where the finger went down/up
        double cornerWeight = 1.6;   // sharp turns of the path the word does not explain
        double cornerAngle = 55.0;   // degrees of turn that count as a deliberate corner
        double cornerSlack = 0.35;   // key widths a corner may miss the template without cost
        int maxCandidates = 6000;    // stop generating after this many survivors
        int maxWordLength = 24;
    };

    SwipeDecoder() = default;
    explicit SwipeDecoder(const Params &p) : m_params(p) {}

    void setKeyMap(const SwipeKeyMap &map);
    const SwipeKeyMap &keyMap() const { return m_map; }

    // `prevWordNode` is the dictionary terminal node of the previous word (0 = none).
    QVector<SwipeCandidate> decode(const QVector<QPointF> &path,
                                   const Dictionary &dict,
                                   const UserDictionary *user = nullptr,
                                   quint32 prevWordNode = 0,
                                   int maxResults = 8) const;

    // Ideal path through the keys of `word` (folded letters only). Exposed for tests.
    QVector<QPointF> templatePath(const QString &word) const;

    static QVector<QPointF> resample(const QVector<QPointF> &pts, int n);

private:
    Params m_params;
    SwipeKeyMap m_map;
};
