#pragma once

#include <QObject>
#include <QStringList>

class QProcess;
class Settings;

// Activates YumiBoard as the system keyboard.
//
// maliit-server only loads plugins from its compiled-in plugin directory on
// the read-only root file system, so a one-time privileged step links our
// plugin there (yumiboard-activate.sh, run through sudo). Choosing the active
// keyboard is a per-user maliit setting and needs no privileges.
//
// NOTE: system updates (OTA) reset the root file system; the link then has to
// be created again. The Setup page shows this state.
class SetupHelper : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool linked READ linked NOTIFY stateChanged)
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString output READ output NOTIFY outputChanged)
    Q_PROPERTY(QString pluginPath READ pluginPath CONSTANT)
    Q_PROPERTY(QString pluginDir READ pluginDir CONSTANT)
    Q_PROPERTY(QString terminalCommand READ terminalCommand CONSTANT)
    Q_PROPERTY(QString maliitConfigFile READ maliitConfigFile CONSTANT)

public:
    explicit SetupHelper(Settings *settings, QObject *parent = nullptr);

    static QString pluginFileName() { return QStringLiteral("libyumiboard-plugin.so"); }

    bool linked() const;
    bool active() const;
    bool busy() const { return m_busy; }
    QString output() const { return m_output; }
    QString pluginPath() const;
    QString pluginDir() const;
    QString terminalCommand() const;
    QString maliitConfigFile() const;

    // Privileged: link / unlink the plugin. The password is passed to sudo on
    // stdin and not kept.
    Q_INVOKABLE void install(const QString &password);
    Q_INVOKABLE void uninstall(const QString &password);
    // Unprivileged: select our keyboard in maliit (or restore the previous one).
    Q_INVOKABLE bool activate();
    Q_INVOKABLE bool deactivate();
    Q_INVOKABLE void refresh();
    // Restarts maliit-server when it still runs a plugin other than the one
    // the system link points to now (after an app update, or after Install
    // moved the link from another YumiBoard package), or when maliit's list
    // of our languages had to be corrected. Returns true if it restarted.
    Q_INVOKABLE bool reloadIfStale();

Q_SIGNALS:
    void stateChanged();
    void busyChanged();
    void outputChanged();
    void finished(bool ok);

private:
    void runPrivileged(const QString &action, const QString &password);
    void restartMaliit();
    bool writeMaliitConfig(bool *changed = nullptr);
    QString loadedPluginPath() const;
    QString scriptPath() const;

    Settings *m_settings;
    QProcess *m_proc = nullptr;
    bool m_busy = false;
    QString m_output;
};
