#pragma once

#include <QHash>
#include <QString>
#include <QVector>

class QIODevice;

// Builds .tkd dictionaries (see dictionary.h) from word lists.
//
// Accepted inputs:
//  * AOSP/HeliBoard ".combined" word lists:
//        dictionary=main:en_us,locale=en_US,...
//         word=the,f=222,flags=,originalFreq=222
//          bigram=first,f=180
//  * Plain lists: one "word<TAB or space>count" per line (counts are mapped
//    to 1..255 on a log scale), or bare words (frequency 128).
class DictionaryBuilder
{
public:
    struct Options {
        bool skipOffensive = true;
        bool skipNotAWord = true;
        int minFrequency = 1;      // drop words below this (0..255 scale)
        int maxWordLength = 48;
        int maxWords = 0;          // keep only the N most frequent words (0 = all)
    };

    DictionaryBuilder() = default;
    explicit DictionaryBuilder(const Options &o) : m_opts(o) {}

    void setLocale(const QString &locale) { m_locale = locale; }
    QString locale() const { return m_locale; }

    // freq: 1..255. Adding a word twice keeps the higher frequency.
    void addWord(const QString &word, int freq);
    void addBigram(const QString &prev, const QString &next, int freq);

    bool parseCombined(QIODevice *in, QString *error = nullptr);
    bool parsePlain(QIODevice *in, QString *error = nullptr);
    // Detects the format from the first line.
    bool parse(QIODevice *in, QString *error = nullptr);

    int wordCount() const { return m_words.size(); }

    QByteArray build() const;
    bool write(const QString &path, QString *error = nullptr) const;

private:
    Options m_opts;
    QString m_locale;
    QHash<QString, int> m_words;
    struct PendingBigram { QString prev, next; int freq; };
    QVector<PendingBigram> m_bigrams;
};
