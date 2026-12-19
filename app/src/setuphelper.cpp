#include "setuphelper.h"

#include "settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>

namespace {
// maliit-framework's persistent settings backend is QSettings with this
// organisation/application, i.e. ~/.config/maliit.org/server.conf.
// (Verify on device; see README "Device verification".)
const char *MaliitOrg = "maliit.org";
const char *MaliitApp = "server";
const QString ActiveKey = QStringLiteral("maliit/onscreen/active");
const QString EnabledKey = QStringLiteral("maliit/onscreen/enabled");

QString multiarchTriplet()
{
    const QString arch = QSysInfo::buildCpuArchitecture();
    if (arch == QLatin1String("arm64"))
        return QStringLiteral("aarch64-linux-gnu");
    if (arch == QLatin1String("arm"))
        return QStringLiteral("arm-linux-gnueabihf");
    if (arch == QLatin1String("i386"))
        return QStringLiteral("i386-linux-gnu");
    return QStringLiteral("x86_64-linux-gnu");
}

QString clickDir()
{
    return QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/..")).canonicalPath();
}
} // namespace

SetupHelper::SetupHelper(Settings *settings, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
{
    // Keep maliit's list of our languages in step with YumiBoard's, so maliit
    // accepts the active one ("... is not enabled" otherwise). maliit reads it
    // at its next start; no restart is forced for this.
    connect(m_settings, &Settings::valueChanged, this, [this](const QString &key) {
        if ((key == SettingKey::Languages || key == SettingKey::ActiveLanguage) && active())
            writeMaliitConfig();
    });
    connect(this, &SetupHelper::finished, this, [this](bool ok) {
        if (ok)
            reloadIfStale();
    });
}

QString SetupHelper::pluginDir() const
{
    return QStringLiteral("/usr/lib/") + multiarchTriplet() + QStringLiteral("/maliit/plugins");
}

QString SetupHelper::pluginPath() const
{
    // Click packages are unpacked to /opt/click.ubuntu.com/<name>/<version>,
    // with a "current" symlink next to them. Linking through "current" keeps
    // the system link valid across app updates.
    const QString dir = clickDir();
    const QString current = QFileInfo(dir).absolutePath() + QStringLiteral("/current");
    if (dir.startsWith(QLatin1String("/opt/click.ubuntu.com/")) && QFileInfo::exists(current))
        return current + QStringLiteral("/lib/") + pluginFileName();
    return dir + QStringLiteral("/lib/") + pluginFileName();
}

QString SetupHelper::scriptPath() const
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/yumiboard-activate.sh");
}

QString SetupHelper::terminalCommand() const
{
    // The script links its own package's plugin; it takes no path.
    return QStringLiteral("sudo %1 install").arg(scriptPath());
}

QString SetupHelper::maliitConfigFile() const
{
    return QSettings(QSettings::NativeFormat, QSettings::UserScope, QLatin1String(MaliitOrg), QLatin1String(MaliitApp))
        .fileName();
}

bool SetupHelper::linked() const
{
    const QFileInfo fi(pluginDir() + QLatin1Char('/') + pluginFileName());
    return fi.exists(); // follows the symlink: false when dangling
}

bool SetupHelper::active() const
{
    QSettings s(QSettings::NativeFormat, QSettings::UserScope, QLatin1String(MaliitOrg), QLatin1String(MaliitApp));
    return s.value(ActiveKey).toString().startsWith(pluginFileName());
}

void SetupHelper::refresh()
{
    Q_EMIT stateChanged();
}

void SetupHelper::install(const QString &password)
{
    runPrivileged(QStringLiteral("install"), password);
}

void SetupHelper::uninstall(const QString &password)
{
    if (active())
        deactivate();
    runPrivileged(QStringLiteral("uninstall"), password);
}

void SetupHelper::runPrivileged(const QString &action, const QString &password)
{
    if (m_busy)
        return;
    m_busy = true;
    Q_EMIT busyChanged();
    m_output.clear();
    Q_EMIT outputChanged();

    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_proc, &QProcess::readyRead, this, [this] {
        m_output += QString::fromLocal8Bit(m_proc->readAll());
        Q_EMIT outputChanged();
    });
    connect(m_proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus status) {
                const bool ok = status == QProcess::NormalExit && code == 0;
                if (!ok && m_output.isEmpty())
                    m_output = tr("Failed (exit code %1). Is the password correct?").arg(code);
                Q_EMIT outputChanged();
                m_proc->deleteLater();
                m_proc = nullptr;
                m_busy = false;
                Q_EMIT busyChanged();
                Q_EMIT stateChanged();
                Q_EMIT finished(ok);
            });
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_output = tr("Could not run sudo.");
            Q_EMIT outputChanged();
            m_proc->deleteLater();
            m_proc = nullptr;
            m_busy = false;
            Q_EMIT busyChanged();
            Q_EMIT finished(false);
        }
    });
    // -S: password on stdin, -k: never reuse a cached credential silently,
    // -p "": no prompt text in our output.
    m_proc->start(QStringLiteral("sudo"), {QStringLiteral("-S"), QStringLiteral("-k"), QStringLiteral("-p"),
                                           QString(), QStringLiteral("--"), scriptPath(), action, pluginPath()});
    if (m_proc && m_proc->waitForStarted(3000)) {
        QByteArray pw = password.toLocal8Bit();
        pw.append('\n');
        m_proc->write(pw);
        pw.fill('\0');
        m_proc->closeWriteChannel();
    }
}

bool SetupHelper::activate()
{
    QSettings s(QSettings::NativeFormat, QSettings::UserScope, QLatin1String(MaliitOrg), QLatin1String(MaliitApp));
    const QString current = s.value(ActiveKey).toString();
    if (!current.startsWith(pluginFileName())) {
        // Remember what to restore on deactivate.
        m_settings->set(SettingKey::PreviousMaliitActive, current);
        m_settings->set(SettingKey::PreviousMaliitEnabled, s.value(EnabledKey).toStringList());
    }
    const bool ok = writeMaliitConfig();
    restartMaliit();
    Q_EMIT stateChanged();
    return ok;
}

bool SetupHelper::writeMaliitConfig(bool *changed)
{
    if (changed)
        *changed = false;
    QSettings s(QSettings::NativeFormat, QSettings::UserScope, QLatin1String(MaliitOrg), QLatin1String(MaliitApp));
    QStringList enabled;
    for (const QString &lang : m_settings->languages())
        enabled << pluginFileName() + QLatin1Char(':') + lang;
    // Keep the previously enabled keyboards after ours. maliit loads every
    // plugin in its folder anyway (removing them saves nothing), and they are
    // the fallback when our link is gone (after a system update): without
    // them the lock screen could end up with no keyboard at all.
    for (const QString &e : m_settings->get(SettingKey::PreviousMaliitEnabled).toStringList()) {
        if (!e.trimmed().isEmpty() && !e.startsWith(pluginFileName()) && !enabled.contains(e))
            enabled << e;
    }
    QString lang = m_settings->stringValue(SettingKey::ActiveLanguage);
    if (!m_settings->languages().contains(lang))
        lang = m_settings->languages().first();
    const QString active = pluginFileName() + QLatin1Char(':') + lang;
    if (s.value(EnabledKey).toStringList() == enabled && s.value(ActiveKey).toString() == active)
        return true;
    if (changed)
        *changed = true;
    s.setValue(EnabledKey, enabled);
    s.setValue(ActiveKey, active);
    s.sync();
    return s.status() == QSettings::NoError;
}

QString SetupHelper::loadedPluginPath() const
{
    QProcess p;
    p.start(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("show"), QStringLiteral("-p"),
                                          QStringLiteral("MainPID"), QStringLiteral("--value"),
                                          QStringLiteral("maliit-server.service")});
    if (!p.waitForFinished(3000))
        return QString();
    const int pid = QString::fromLatin1(p.readAllStandardOutput()).trimmed().toInt();
    if (pid <= 0)
        return QString();
    QFile maps(QStringLiteral("/proc/%1/maps").arg(pid));
    if (!maps.open(QIODevice::ReadOnly))
        return QString();
    // /proc files report size 0, so atEnd() is true at once: read it whole.
    const QByteArray all = maps.readAll();
    const QByteArray name = pluginFileName().toLatin1();
    for (const QByteArray &raw : all.split('\n')) {
        const QByteArray line = raw.trimmed();
        const int slash = line.indexOf('/');
        if (slash >= 0 && line.contains(name))
            return QString::fromLocal8Bit(line.mid(slash)); // may end in " (deleted)"
    }
    return QString();
}

bool SetupHelper::reloadIfStale()
{
    if (!active() || !linked())
        return false;
    // maliit's language list may predate a language change (or an older
    // version that did not keep it in step).
    bool configChanged = false;
    writeMaliitConfig(&configChanged);
    const QString loaded = loadedPluginPath();
    if (loaded.isEmpty())
        return false; // not running, or no plugin of ours loaded yet
    const QString linkedTo = QFileInfo(pluginDir() + QLatin1Char('/') + pluginFileName()).canonicalFilePath();
    const bool stale = loaded.endsWith(QLatin1String(" (deleted)")) || QFileInfo(loaded).canonicalFilePath() != linkedTo;
    if (!stale && !configChanged)
        return false;
    restartMaliit();
    Q_EMIT stateChanged();
    return true;
}

bool SetupHelper::deactivate()
{
    QSettings s(QSettings::NativeFormat, QSettings::UserScope, QLatin1String(MaliitOrg), QLatin1String(MaliitApp));
    const QString prevActive = m_settings->stringValue(SettingKey::PreviousMaliitActive);
    const QStringList prevEnabled = m_settings->get(SettingKey::PreviousMaliitEnabled).toStringList();
    if (prevActive.isEmpty() || prevActive.startsWith(pluginFileName()))
        s.remove(ActiveKey); // maliit falls back to its default plugin
    else
        s.setValue(ActiveKey, prevActive);
    if (prevEnabled.isEmpty())
        s.remove(EnabledKey);
    else
        s.setValue(EnabledKey, prevEnabled);
    s.sync();
    restartMaliit();
    Q_EMIT stateChanged();
    return s.status() == QSettings::NoError;
}

void SetupHelper::restartMaliit()
{
    // Ubuntu Touch 24.04 runs maliit-server as a systemd user service. If that
    // fails, terminating it lets the session restart it.
    QProcess p;
    p.start(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("restart"),
                                          QStringLiteral("maliit-server.service")});
    if (!p.waitForFinished(5000) || p.exitCode() != 0)
        QProcess::execute(QStringLiteral("pkill"), {QStringLiteral("-x"), QStringLiteral("maliit-server")});
}
