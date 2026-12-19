#include "packmanager.h"

#include "packs/packregistry.h"
#include "paths.h"
#include "settings.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
const QString IndexUrlKey = SettingKey::PackIndexUrl;
constexpr qint64 MaxFileSize = 64 * 1024 * 1024; // a dictionary is ~5-10 MB

QString defaultIndexUrl()
{
#ifdef YUMIBOARD_PACK_INDEX_URL
    return QStringLiteral(YUMIBOARD_PACK_INDEX_URL);
#else
    return QString();
#endif
}
} // namespace

PackManager::PackManager(Settings *settings, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
    , m_net(new QNetworkAccessManager(this))
{
    m_net->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    connect(m_settings, &Settings::valueChanged, this, [this](const QString &key) {
        if (key == IndexUrlKey)
            Q_EMIT indexUrlChanged();
    });
}

QString PackManager::indexUrl() const
{
    const QString v = m_settings->get(IndexUrlKey).toString();
    return v.isEmpty() ? defaultIndexUrl() : v;
}

void PackManager::setIndexUrl(const QString &url)
{
    m_settings->set(IndexUrlKey, url.trimmed());
}

bool PackManager::isSafeId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z]{2,3}(_[A-Za-z0-9]{2,8})?$"));
    return re.match(id).hasMatch();
}

bool PackManager::isSafePath(const QString &path)
{
    if (path.isEmpty() || path.startsWith(QLatin1Char('/')) || path.contains(QLatin1Char('\\')))
        return false;
    for (const QString &part : path.split(QLatin1Char('/'))) {
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String(".."))
            return false;
    }
    return true;
}

QVariantList PackManager::parseIndex(const QByteArray &json, QString *error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (!doc.isObject()) {
        if (error)
            *error = tr("The language list is not valid JSON (%1).").arg(pe.errorString());
        return {};
    }
    QVariantList out;
    for (const QJsonValue &pv : doc.object().value(QStringLiteral("packs")).toArray()) {
        const QJsonObject p = pv.toObject();
        const QString id = p.value(QStringLiteral("id")).toString();
        if (!isSafeId(id))
            continue;
        QVariantList files;
        bool ok = true;
        bool hasManifest = false;
        for (const QJsonValue &fv : p.value(QStringLiteral("files")).toArray()) {
            const QJsonObject f = fv.toObject();
            const QString path = f.value(QStringLiteral("path")).toString();
            const QString url = f.value(QStringLiteral("url")).toString();
            const QString sha = f.value(QStringLiteral("sha256")).toString().toLower();
            const qint64 size = qint64(f.value(QStringLiteral("size")).toDouble(-1));
            if (!isSafePath(path) || url.isEmpty() || sha.size() != 64 || size < 0 || size > MaxFileSize) {
                ok = false;
                break;
            }
            hasManifest |= path == QLatin1String("manifest.json");
            files.append(QVariantMap{
                {QStringLiteral("path"), path},
                {QStringLiteral("url"), url},
                {QStringLiteral("sha256"), sha},
                {QStringLiteral("size"), size},
                {QStringLiteral("compressed"), f.value(QStringLiteral("compressed")).toBool()},
                {QStringLiteral("download"), f.value(QStringLiteral("download")).toDouble(double(size))},
            });
        }
        if (!ok || !hasManifest)
            continue;
        out.append(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("name"), p.value(QStringLiteral("name")).toString(id)},
            {QStringLiteral("nativeName"), p.value(QStringLiteral("nativeName")).toString()},
            {QStringLiteral("version"), p.value(QStringLiteral("version")).toInt()},
            {QStringLiteral("license"), p.value(QStringLiteral("license")).toString()},
            {QStringLiteral("downloadSize"), p.value(QStringLiteral("downloadSize")).toDouble()},
            {QStringLiteral("files"), files},
        });
    }
    return out;
}

QByteArray PackManager::verifyFile(const QVariantMap &file, const QByteArray &downloaded, QString *error)
{
    QByteArray data = downloaded;
    const qint64 size = file.value(QStringLiteral("size")).toLongLong();
    if (file.value(QStringLiteral("compressed")).toBool()) {
        // qCompress format: 4-byte big-endian length + zlib stream. Check the
        // announced length before inflating so a bogus file cannot exhaust memory.
        if (data.size() < 4) {
            *error = tr("Download is truncated.");
            return {};
        }
        const quint32 announced = (quint32(uchar(data[0])) << 24) | (quint32(uchar(data[1])) << 16)
                                  | (quint32(uchar(data[2])) << 8) | quint32(uchar(data[3]));
        if (qint64(announced) != size) {
            *error = tr("Download has an unexpected size.");
            return {};
        }
        data = qUncompress(data);
    }
    if (data.size() != size) {
        *error = tr("Download has an unexpected size.");
        return {};
    }
    const QByteArray sha = QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
    if (sha != file.value(QStringLiteral("sha256")).toString().toLatin1()) {
        *error = tr("Checksum mismatch: the download is corrupt or was tampered with.");
        return {};
    }
    return data;
}

QVariantMap PackManager::entry(const QString &id) const
{
    for (const QVariant &v : m_index) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id)
            return m;
    }
    return {};
}

QVariantList PackManager::available() const
{
    QHash<QString, PackInfo> have;
    for (const PackInfo &p : PackRegistry::installed())
        have.insert(p.id, p);
    QVariantList out;
    for (const QVariant &v : m_index) {
        QVariantMap m = v.toMap();
        const PackInfo p = have.value(m.value(QStringLiteral("id")).toString());
        m.insert(QStringLiteral("installed"), p.isValid());
        m.insert(QStringLiteral("installedVersion"), p.version);
        m.insert(QStringLiteral("builtin"), p.builtin);
        m.insert(QStringLiteral("updatable"), p.isValid() && m.value(QStringLiteral("version")).toInt() > p.version);
        m.remove(QStringLiteral("files"));
        out.append(m);
    }
    return out;
}

QVariantList PackManager::installed() const
{
    QVariantList out;
    for (const PackInfo &p : PackRegistry::installed())
        out.append(p.toVariant());
    return out;
}

void PackManager::rescan()
{
    Q_EMIT installedChanged();
    Q_EMIT availableChanged();
}

void PackManager::setBusy(bool busy, const QString &id)
{
    m_busy = busy;
    m_installingId = id;
    Q_EMIT busyChanged();
}

void PackManager::setError(const QString &e)
{
    m_error = e;
    Q_EMIT errorChanged();
}

void PackManager::refresh()
{
    if (m_busy)
        return;
    const QUrl url(indexUrl());
    if (!url.isValid() || url.scheme() != QLatin1String("https")) {
        setError(url.isEmpty() ? tr("No language server is configured. Enter the address of an index.json.")
                               : tr("The language server address must start with https://"));
        return;
    }
    setError(QString());
    setBusy(true);
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    m_reply = m_net->get(req);
    connect(m_reply, &QNetworkReply::finished, this, [this, reply = m_reply.data()] {
        reply->deleteLater();
        setBusy(false);
        if (reply->error() != QNetworkReply::NoError) {
            setError(tr("Could not load the language list: %1").arg(reply->errorString()));
            return;
        }
        QString e;
        const QVariantList idx = parseIndex(reply->readAll(), &e);
        if (!e.isEmpty()) {
            setError(e);
            return;
        }
        m_index = idx;
        Q_EMIT availableChanged();
    });
}

void PackManager::install(const QString &id)
{
    if (m_busy)
        return;
    const QVariantMap e = entry(id);
    if (e.isEmpty()) {
        setError(tr("Unknown language pack %1.").arg(id));
        return;
    }
    setError(QString());
    m_files = e.value(QStringLiteral("files")).toList();
    m_fileIndex = 0;
    m_bytesDone = 0;
    m_bytesTotal = 0;
    for (const QVariant &f : qAsConst(m_files))
        m_bytesTotal += qint64(f.toMap().value(QStringLiteral("download")).toDouble());
    m_stageDir = Paths::userPacksDir() + QStringLiteral("/.") + id + QStringLiteral(".partial");
    QDir(m_stageDir).removeRecursively();
    if (!QDir().mkpath(m_stageDir)) {
        setError(tr("Cannot write to %1.").arg(Paths::userPacksDir()));
        return;
    }
    m_progress = 0;
    Q_EMIT progressChanged();
    setBusy(true, id);
    downloadNext();
}

void PackManager::cancel()
{
    if (m_reply)
        m_reply->abort();
}

void PackManager::downloadNext()
{
    if (m_fileIndex >= m_files.size()) {
        finishInstall();
        return;
    }
    const QVariantMap f = m_files.at(m_fileIndex).toMap();
    const QUrl url = QUrl(indexUrl()).resolved(QUrl(f.value(QStringLiteral("url")).toString()));
    if (url.scheme() != QLatin1String("https")) {
        failInstall(tr("Refusing to download over an insecure connection."));
        return;
    }
    m_reply = m_net->get(QNetworkRequest(url));
    m_reply->setReadBufferSize(0);
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64) {
        if (m_bytesTotal > 0) {
            m_progress = qBound(0.0, double(m_bytesDone + received) / double(m_bytesTotal), 1.0);
            Q_EMIT progressChanged();
        }
        if (received > MaxFileSize && m_reply)
            m_reply->abort();
    });
    connect(m_reply, &QNetworkReply::finished, this, [this, f, reply = m_reply.data()] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            failInstall(reply->error() == QNetworkReply::OperationCanceledError
                            ? tr("Download cancelled.")
                            : tr("Download failed: %1").arg(reply->errorString()));
            return;
        }
        QString e;
        const QByteArray data = verifyFile(f, reply->readAll(), &e);
        if (!e.isEmpty()) {
            failInstall(e);
            return;
        }
        const QString path = m_stageDir + QLatin1Char('/') + f.value(QStringLiteral("path")).toString();
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
            failInstall(tr("Cannot write %1.").arg(path));
            return;
        }
        m_bytesDone += qint64(f.value(QStringLiteral("download")).toDouble());
        ++m_fileIndex;
        downloadNext();
    });
}

void PackManager::finishInstall()
{
    const QString id = m_installingId;
    QString e;
    const PackInfo p = PackRegistry::readManifest(m_stageDir, &e);
    if (!p.isValid() || p.id != id) {
        failInstall(tr("The downloaded pack is invalid (%1).").arg(e.isEmpty() ? tr("wrong id") : e));
        return;
    }
    const QString dest = Paths::userPacksDir() + QLatin1Char('/') + id;
    const QString old = dest + QStringLiteral(".old");
    QDir(old).removeRecursively();
    if (QFileInfo::exists(dest) && !QDir().rename(dest, old)) {
        failInstall(tr("Cannot replace the installed pack."));
        return;
    }
    if (!QDir().rename(m_stageDir, dest)) {
        QDir().rename(old, dest);
        failInstall(tr("Cannot install the pack."));
        return;
    }
    QDir(old).removeRecursively();
    // Enable a freshly downloaded language right away. Done here rather than
    // in the page, which may have been closed while the download ran.
    QStringList langs = m_settings->languages();
    if (!langs.contains(id)) {
        langs << id;
        m_settings->set(SettingKey::Languages, langs);
    }
    m_progress = 1;
    Q_EMIT progressChanged();
    setBusy(false);
    Q_EMIT installedChanged();
    Q_EMIT availableChanged();
    Q_EMIT packInstalled(id);
}

void PackManager::failInstall(const QString &e)
{
    QDir(m_stageDir).removeRecursively();
    setBusy(false);
    setError(e);
}

bool PackManager::uninstall(const QString &id)
{
    if (!isSafeId(id) || m_busy)
        return false;
    const QString dir = Paths::userPacksDir() + QLatin1Char('/') + id;
    if (!QFileInfo(dir).isDir())
        return false; // bundled packs cannot be removed
    if (!QDir(dir).removeRecursively())
        return false;
    // Disable the language unless a bundled copy remains.
    if (!PackRegistry::find(id).isValid()) {
        QStringList langs = m_settings->languages();
        langs.removeAll(id);
        if (langs.isEmpty())
            langs << QStringLiteral("en_US");
        m_settings->set(SettingKey::Languages, langs);
        if (m_settings->stringValue(SettingKey::ActiveLanguage) == id)
            m_settings->set(SettingKey::ActiveLanguage, langs.first());
    }
    Q_EMIT installedChanged();
    Q_EMIT availableChanged();
    return true;
}
