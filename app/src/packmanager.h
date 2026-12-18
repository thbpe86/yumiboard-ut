#pragma once

#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariantList>

class QNetworkAccessManager;
class QNetworkReply;
class Settings;

// Language pack catalogue + installer for the settings app.
//
// The catalogue is an index.json produced by tools/packbuilder:
//   {"version": 1, "packs": [{"id", "name", "nativeName", "version", "license",
//     "downloadSize", "files": [{"path", "url", "sha256", "size", "compressed"}]}]}
// File URLs are relative to the index URL. Each file is verified against its
// SHA-256 (of the uncompressed content) before anything is installed; a pack
// is staged in a temporary directory and swapped in atomically.
class PackManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString indexUrl READ indexUrl WRITE setIndexUrl NOTIFY indexUrlChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString installingId READ installingId NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QVariantList available READ available NOTIFY availableChanged)
    Q_PROPERTY(QVariantList installed READ installed NOTIFY installedChanged)

public:
    explicit PackManager(Settings *settings, QObject *parent = nullptr);

    QString indexUrl() const;
    void setIndexUrl(const QString &url);
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }
    QString installingId() const { return m_installingId; }
    double progress() const { return m_progress; }
    QVariantList available() const;
    QVariantList installed() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void install(const QString &id);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE bool uninstall(const QString &id);
    Q_INVOKABLE void rescan();

    // Exposed for tests: parse an index document. Invalid entries are dropped.
    static QVariantList parseIndex(const QByteArray &json, QString *error = nullptr);
    // Verify one downloaded file against its index entry; returns the content to write.
    static QByteArray verifyFile(const QVariantMap &file, const QByteArray &downloaded, QString *error);
    static bool isSafeId(const QString &id);
    static bool isSafePath(const QString &path);

Q_SIGNALS:
    void indexUrlChanged();
    void busyChanged();
    void errorChanged();
    void progressChanged();
    void availableChanged();
    void installedChanged();
    void packInstalled(const QString &id);

private:
    void setBusy(bool busy, const QString &id = QString());
    void setError(const QString &e);
    void downloadNext();
    void finishInstall();
    void failInstall(const QString &e);
    QVariantMap entry(const QString &id) const;

    Settings *m_settings;
    QNetworkAccessManager *m_net;
    QPointer<QNetworkReply> m_reply;
    QVariantList m_index;
    bool m_busy = false;
    QString m_error;
    QString m_installingId;
    double m_progress = 0;

    // install state
    QVariantList m_files;
    int m_fileIndex = 0;
    qint64 m_bytesDone = 0;
    qint64 m_bytesTotal = 0;
    QString m_stageDir;
};
