#pragma once

#include "swipedecoder.h"

#include <QMetaType>
#include <QString>
#include <QVector>

class Dictionary;
class UserDictionary;

struct Suggestion {
    enum Kind { Verbatim, Completion, Correction, NextWord, Swipe };
    QString word;
    double score = 0;
    Kind kind = Completion;
};
Q_DECLARE_METATYPE(Suggestion)

struct PredictionResult {
    QVector<Suggestion> suggestions; // best first, verbatim not included
    QString autocorrect;             // replacement to apply on space, empty = none
    bool typedIsKnown = false;
};
Q_DECLARE_METATYPE(PredictionResult)

// Completion + spelling correction for tapped input, and next-word prediction.
class Predictor
{
public:
    struct Params {
        double freqWeight = 1.0;       // per 32 frequency steps
        double distPenalty = 2.6;      // per unit of edit distance
        double neighbourCost = 0.55;   // substitution with an adjacent key
        double transposeCost = 0.7;
        double indelCost = 0.85;       // missing / extra letter
        double doubleLetterCost = 0.3; // missing / extra repeated letter ("helo" -> "hello")
        double firstLetterIndelCost = 1.3;
        double completionPenalty = 0.35; // per extra character beyond the prefix
    };

    Predictor() = default;
    explicit Predictor(const Params &p) : m_params(p) {}

    void setKeyMap(const SwipeKeyMap &map) { m_map = map; }

    // autocorrectLevel: 0 off, 1 normal, 2 aggressive.
    PredictionResult predict(const QString &typed, const QString &prevWord,
                             const Dictionary &dict, const UserDictionary *user,
                             int maxResults, int autocorrectLevel) const;

    QVector<Suggestion> completions(const QString &prefix, const Dictionary &dict, int max) const;
    QVector<Suggestion> corrections(const QString &typed, const Dictionary &dict, double maxDist) const;
    QVector<Suggestion> nextWords(const QString &prevWord, const Dictionary &dict, int max) const;

    // Copies the capitalisation pattern of `typed` onto `word`.
    static QString applyCase(const QString &word, const QString &typed);

private:
    double substitutionCost(quint32 a, quint32 b) const;

    Params m_params;
    SwipeKeyMap m_map;
};
