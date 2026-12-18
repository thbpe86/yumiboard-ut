#include "paths.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QStandardPaths>

namespace {

QString g_shareHint;

QString envDir(const char *name)
{
    const QByteArray v = qgetenv(name);
    return v.isEmpty() ? QString() : QDir::cleanPath(QString::fromLocal8Bit(v));
}

QString ensure(const QString &dir)
{
    QDir().mkpath(dir);
    return dir;
}

} // namespace

namespace Paths {

void setShareDirHint(const QString &dir)
{
    g_shareHint = QDir::cleanPath(dir);
}

QString shareDir()
{
    static QString cached;
    const QString env = envDir("YUMIBOARD_SHARE_DIR");
    if (!env.isEmpty())
        return env;
    if (!g_shareHint.isEmpty() && QFileInfo::exists(g_shareHint + QStringLiteral("/themes")))
        return g_shareHint;
    if (!cached.isEmpty())
        return cached;
    const QStringList candidates = {
        QStringLiteral(YUMIBOARD_INSTALL_DATA_DIR),
        QStringLiteral(YUMIBOARD_SOURCE_DATA_DIR),
    };
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c + QStringLiteral("/themes"))) {
            cached = c;
            return cached;
        }
    }
    cached = candidates.first();
    return cached;
}

QString configDir()
{
    const QString env = envDir("YUMIBOARD_CONFIG_DIR");
    if (!env.isEmpty())
        return ensure(env);
    return ensure(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                  + QStringLiteral("/yumiboard"));
}

QString settingsFile()
{
    return configDir() + QStringLiteral("/settings.ini");
}

QString dataDir()
{
    const QString env = envDir("YUMIBOARD_DATA_DIR");
    if (!env.isEmpty())
        return ensure(env);
    return ensure(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                  + QStringLiteral("/yumiboard"));
}

QString userPacksDir() { return ensure(dataDir() + QStringLiteral("/packs")); }
QString userThemesDir() { return ensure(dataDir() + QStringLiteral("/themes")); }
QString userDictDir() { return ensure(dataDir() + QStringLiteral("/userdict")); }

QString cacheDir()
{
    return ensure(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
                  + QStringLiteral("/yumiboard"));
}

QString bundledPacksDir() { return shareDir() + QStringLiteral("/packs"); }
QString bundledThemesDir() { return shareDir() + QStringLiteral("/themes"); }
QString bundledLayoutsDir() { return shareDir() + QStringLiteral("/layouts"); }

qreal dpScale()
{
    // GRID_UNIT_PX is the device density in physical pixels per grid unit.
    // On Ubuntu Touch the QPA plugin already turns that density into the
    // screen's devicePixelRatio, and Qt Quick coordinates are logical pixels,
    // so only the part of the density the platform did not apply is left.
    static qreal scale = -1;
    if (scale > 0)
        return scale;
    bool ok = false;
    const qreal gu = qEnvironmentVariable("GRID_UNIT_PX").toDouble(&ok);
    if (!ok || gu <= 0)
        return scale = 1.0;
    const qreal density = gu / 8.0;
    QScreen *screen = qGuiApp ? QGuiApplication::primaryScreen() : nullptr;
    if (!screen)
        return density; // no screen yet: do not cache a guess
    const qreal dpr = screen->devicePixelRatio();
    scale = qMax<qreal>(1.0, density / (dpr > 0 ? dpr : 1.0));
    return scale;
}

qreal dp(qreal value)
{
    return value * dpScale();
}

} // namespace Paths
