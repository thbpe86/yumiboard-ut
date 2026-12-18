#include "engine.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QMetaObject>

static void registerTypes()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    qRegisterMetaType<SwipeKeyMap>();
    qRegisterMetaType<SwipeCandidate>();
    qRegisterMetaType<QVector<SwipeCandidate>>();
    qRegisterMetaType<QVector<QPointF>>();
    qRegisterMetaType<Suggestion>();
    qRegisterMetaType<PredictionResult>();
}

EngineWorker::EngineWorker(const QAtomicInt *latestSwipe)
    : m_latestSwipe(latestSwipe)
{
    m_flushTimer = new QTimer(this);
    m_flushTimer->setInterval(30000);
    connect(m_flushTimer, &QTimer::timeout, this, &EngineWorker::flush);
}

EngineWorker::~EngineWorker()
{
    flush();
}

void EngineWorker::loadLanguage(const QString &language, const QString &dictPath, const QString &userDictPath)
{
    flush();
    m_language = language;
    QString error;
    bool ok = true;
    m_dict.close();
    if (dictPath.isEmpty() || !QFileInfo::exists(dictPath)) {
        ok = false;
        error = QStringLiteral("no dictionary for ") + language;
    } else {
        ok = m_dict.open(dictPath, &error);
    }
    m_user.load(userDictPath);
    if (!m_flushTimer->isActive())
        m_flushTimer->start();
    Q_EMIT languageLoaded(language, ok, error);
}

void EngineWorker::setKeyMap(const SwipeKeyMap &map)
{
    m_decoder.setKeyMap(map);
    m_predictor.setKeyMap(map);
}

void EngineWorker::decodeSwipe(int seq, const QVector<QPointF> &path, const QString &prevWord, int maxResults)
{
    // Live previews pile up while the finger moves: only decode the newest.
    if (m_latestSwipe && seq != m_latestSwipe->loadAcquire())
        return;
    QElapsedTimer t;
    t.start();
    quint32 prev = 0;
    if (!prevWord.isEmpty() && m_dict.isValid()) {
        prev = m_dict.find(prevWord);
        if (!prev)
            prev = m_dict.find(prevWord.toLower());
    }
    const auto result = m_decoder.decode(path, m_dict, &m_user, prev, maxResults);
    Q_EMIT swipeDecoded(seq, result, t.nsecsElapsed() / 1000);
}

void EngineWorker::predict(int seq, const QString &typed, const QString &prevWord, int maxResults, int autocorrectLevel)
{
    Q_EMIT predicted(seq, m_predictor.predict(typed, prevWord, m_dict, &m_user, maxResults, autocorrectLevel));
}

void EngineWorker::learn(const QString &word, int weight)
{
    // Only words the main dictionary does not know need to be remembered.
    if (m_dict.isValid() && m_dict.frequency(word) > 0)
        return;
    m_user.learn(word, weight);
}

void EngineWorker::forget(const QString &word)
{
    m_user.forget(word);
}

void EngineWorker::flush()
{
    if (m_user.isDirty())
        m_user.save();
}

EngineHost::EngineHost(QObject *parent)
    : QObject(parent)
{
    registerTypes();
    m_thread.setObjectName(QStringLiteral("yumiboard-engine"));
    m_worker = new EngineWorker(&m_latestSwipe);
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &EngineWorker::languageLoaded, this, &EngineHost::languageLoaded);
    connect(m_worker, &EngineWorker::swipeDecoded, this, &EngineHost::swipeDecoded);
    connect(m_worker, &EngineWorker::predicted, this, &EngineHost::predicted);
    m_thread.start();
}

EngineHost::~EngineHost()
{
    QMetaObject::invokeMethod(m_worker, &EngineWorker::flush, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}

void EngineHost::loadLanguage(const QString &language, const QString &dictPath, const QString &userDictPath)
{
    QMetaObject::invokeMethod(m_worker, [=] { m_worker->loadLanguage(language, dictPath, userDictPath); },
                              Qt::QueuedConnection);
}

void EngineHost::setKeyMap(const SwipeKeyMap &map)
{
    QMetaObject::invokeMethod(m_worker, [=] { m_worker->setKeyMap(map); }, Qt::QueuedConnection);
}

int EngineHost::decodeSwipe(const QVector<QPointF> &path, const QString &prevWord, int maxResults)
{
    const int seq = ++m_swipeSeq;
    m_latestSwipe.storeRelease(seq);
    QMetaObject::invokeMethod(m_worker, [=] { m_worker->decodeSwipe(seq, path, prevWord, maxResults); },
                              Qt::QueuedConnection);
    return seq;
}

int EngineHost::predict(const QString &typed, const QString &prevWord, int maxResults, int autocorrectLevel)
{
    const int seq = ++m_predictSeq;
    QMetaObject::invokeMethod(m_worker,
                              [=] { m_worker->predict(seq, typed, prevWord, maxResults, autocorrectLevel); },
                              Qt::QueuedConnection);
    return seq;
}

void EngineHost::learn(const QString &word, int weight)
{
    QMetaObject::invokeMethod(m_worker, [=] { m_worker->learn(word, weight); }, Qt::QueuedConnection);
}

void EngineHost::forget(const QString &word)
{
    QMetaObject::invokeMethod(m_worker, [=] { m_worker->forget(word); }, Qt::QueuedConnection);
}
