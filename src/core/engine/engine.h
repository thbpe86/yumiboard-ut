#pragma once

#include "dictionary.h"
#include "predictor.h"
#include "swipedecoder.h"
#include "userdict.h"

#include <QAtomicInt>
#include <QObject>
#include <QPointF>
#include <QThread>
#include <QTimer>
#include <QVector>
#include <memory>

Q_DECLARE_METATYPE(SwipeKeyMap)
Q_DECLARE_METATYPE(SwipeCandidate)

// Lives on the engine thread. All public slots are invoked via queued calls
// from EngineHost; results are reported through signals carrying the request
// sequence number so the GUI side can drop stale answers.
class EngineWorker : public QObject
{
    Q_OBJECT
public:
    explicit EngineWorker(const QAtomicInt *latestSwipe = nullptr);
    ~EngineWorker() override;

public Q_SLOTS:
    void loadLanguage(const QString &language, const QString &dictPath, const QString &userDictPath);
    void setKeyMap(const SwipeKeyMap &map);
    void decodeSwipe(int seq, const QVector<QPointF> &path, const QString &prevWord, int maxResults);
    void predict(int seq, const QString &typed, const QString &prevWord, int maxResults, int autocorrectLevel);
    void learn(const QString &word, int weight);
    void forget(const QString &word);
    void flush();

Q_SIGNALS:
    void languageLoaded(const QString &language, bool ok, const QString &error);
    void swipeDecoded(int seq, const QVector<SwipeCandidate> &candidates, qint64 micros);
    void predicted(int seq, const PredictionResult &result);

private:
    QString m_language;
    Dictionary m_dict;
    UserDictionary m_user;
    SwipeDecoder m_decoder;
    Predictor m_predictor;
    QTimer *m_flushTimer = nullptr;
    const QAtomicInt *m_latestSwipe = nullptr;
};

// Owns the worker thread. Thread-safe: every method posts to the worker.
class EngineHost : public QObject
{
    Q_OBJECT
public:
    explicit EngineHost(QObject *parent = nullptr);
    ~EngineHost() override;

    void loadLanguage(const QString &language, const QString &dictPath, const QString &userDictPath);
    void setKeyMap(const SwipeKeyMap &map);
    int decodeSwipe(const QVector<QPointF> &path, const QString &prevWord, int maxResults = 8);
    int predict(const QString &typed, const QString &prevWord, int maxResults, int autocorrectLevel);
    void learn(const QString &word, int weight = 1);
    void forget(const QString &word);

    int lastSwipeSeq() const { return m_swipeSeq; }
    int lastPredictSeq() const { return m_predictSeq; }

Q_SIGNALS:
    void languageLoaded(const QString &language, bool ok, const QString &error);
    void swipeDecoded(int seq, const QVector<SwipeCandidate> &candidates, qint64 micros);
    void predicted(int seq, const PredictionResult &result);

private:
    QThread m_thread;
    EngineWorker *m_worker = nullptr;
    int m_swipeSeq = 0;
    int m_predictSeq = 0;
    QAtomicInt m_latestSwipe;
};
