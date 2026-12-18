#include "plugin.h"
#include "inputmethod.h"
#include "paths.h"

#include <QDir>
#include <QFileInfo>
#include <dlfcn.h>

QString YumiBoardPlugin::name() const
{
    return QStringLiteral("yumiboard");
}

// The plugin may be loaded through a symlink in the system plugin directory;
// resolve it to find the click package's data directory next to it:
//   <click>/lib/libyumiboard-plugin.so  ->  <click>/share/yumiboard
static QString pluginShareDir()
{
    Dl_info info;
    if (dladdr(reinterpret_cast<void *>(&pluginShareDir), &info) == 0 || !info.dli_fname)
        return QString();
    const QFileInfo fi(QFileInfo(QString::fromLocal8Bit(info.dli_fname)).canonicalFilePath());
    QDir dir = fi.absoluteDir();
    dir.cdUp();
    return dir.absoluteFilePath(QStringLiteral("share/yumiboard"));
}

MAbstractInputMethod *YumiBoardPlugin::createInputMethod(MAbstractInputMethodHost *host)
{
    Paths::setShareDirHint(pluginShareDir());
    return new InputMethod(host);
}

QSet<Maliit::HandlerState> YumiBoardPlugin::supportedStates() const
{
    return {Maliit::OnScreen};
}
