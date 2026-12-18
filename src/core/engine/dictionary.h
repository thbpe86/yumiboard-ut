#pragma once

#include <QFile>
#include <QString>
#include <QVector>
#include <QtGlobal>

// Binary dictionary (.tkd) – a frequency-annotated trie that is memory-mapped
// straight from disk, so loading is O(1) and the pages are shared/evictable.
//
// Layout (little endian, see DictionaryBuilder for the writer):
//   TkdHeader (64 bytes)
//   TkdNode[nodeCount]   node 0 is the root; children of a node are stored
//                        contiguously and sorted by code point
//   TkdBigram[bigramCount] sorted by (prev, next)
namespace tkd {

constexpr char Magic[4] = {'T', 'K', 'D', '1'};
constexpr quint32 Version = 1;

#pragma pack(push, 1)
struct Header {
    char magic[4];
    quint32 version;
    quint32 nodeCount;
    quint32 wordCount;
    quint32 nodesOffset;
    quint32 bigramCount;
    quint32 bigramsOffset;
    char locale[16];
    quint32 reserved[5];
};

struct Node {
    quint32 ch;          // Unicode code point (0 for the root)
    quint32 firstChild;  // index of the first child, 0 = no children
    quint32 parent;      // index of the parent node
    quint16 childCount;
    quint8 freq;         // 0 = not the end of a word, 1..255 = word frequency
    quint8 maxFreq;      // highest freq anywhere in this subtree (pruning)
};

struct Bigram {
    quint32 prev;  // terminal node of the previous word
    quint32 next;  // terminal node of the following word
    quint8 freq;
    quint8 pad[3];
};
#pragma pack(pop)

static_assert(sizeof(Header) == 64, "unexpected header size");
static_assert(sizeof(Node) == 16, "unexpected node size");
static_assert(sizeof(Bigram) == 12, "unexpected bigram size");

} // namespace tkd

class Dictionary
{
public:
    Dictionary() = default;
    ~Dictionary();
    Dictionary(const Dictionary &) = delete;
    Dictionary &operator=(const Dictionary &) = delete;

    bool open(const QString &path, QString *error = nullptr);
    // Use an in-memory image (tests, small user dictionaries).
    bool openData(const QByteArray &data, QString *error = nullptr);
    void close();

    bool isValid() const { return m_nodes != nullptr; }
    quint32 nodeCount() const { return m_nodeCount; }
    quint32 wordCount() const { return m_wordCount; }
    QString locale() const { return m_locale; }

    const tkd::Node &node(quint32 i) const { return m_nodes[i]; }
    static constexpr quint32 root() { return 0; }

    // Child of `n` with exactly code point `ch`, or 0 when absent.
    quint32 child(quint32 n, quint32 ch) const;

    // Exact (case-sensitive) lookup, returns the terminal node or 0.
    quint32 find(const QString &word) const;
    // Frequency of the word, matching case-insensitively (best variant). 0 = unknown.
    int frequency(const QString &word, QString *canonical = nullptr) const;

    // Rebuild the word that ends at terminal node `n`.
    QString wordAt(quint32 n) const;

    // Frequency of `next` following `prev` (both terminal nodes); 0 if unknown.
    int bigramFrequency(quint32 prev, quint32 next) const;
    // All successors of `prev`, as (terminal node, freq).
    QVector<QPair<quint32, int>> bigramsFrom(quint32 prev) const;

private:
    bool attach(const uchar *base, qint64 size, QString *error);

    QFile m_file;
    QByteArray m_data;
    const uchar *m_base = nullptr;
    const tkd::Node *m_nodes = nullptr;
    const tkd::Bigram *m_bigrams = nullptr;
    quint32 m_nodeCount = 0;
    quint32 m_wordCount = 0;
    quint32 m_bigramCount = 0;
    QString m_locale;
};

// Case folding used everywhere the engine compares letters: lowercase and
// strip diacritics (é -> e, ß stays ß). Returns 0 for characters that should be
// ignored for matching (apostrophes, hyphens).
quint32 foldChar(quint32 ch);
QString foldWord(const QString &w);
// Iterate code points of a QString.
QVector<quint32> codePoints(const QString &s);
