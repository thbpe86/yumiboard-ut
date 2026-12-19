// YumiBoard settings app: setup, languages, layout/size, typing,
// themes (with an on-device theme editor) and feedback.
//
// The app shares state with the keyboard plugin only through files
// (settings.ini, user themes, language packs); the running keyboard applies
// every change live.

#include "keyboard/keyboardcontroller.h"
#include "packmanager.h"
#include "paths.h"
#include "render/keyboarditem.h"
#include "settings.h"
#include "setuphelper.h"
#include "theme/themestore.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLibraryInfo>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <unistd.h>
#include <vector>

static void chooseControlsStyle()
{
    if (qEnvironmentVariableIsSet("QT_QUICK_CONTROLS_STYLE"))
        return;
    // Prefer Ubuntu Touch's Suru style when installed, Material otherwise.
    const QString base = QLibraryInfo::location(QLibraryInfo::Qml2ImportsPath) + QStringLiteral("/QtQuick/Controls.2/");
    for (const char *style : {"Suru", "Material"}) {
        if (QFileInfo::exists(base + QLatin1String(style))) {
            qputenv("QT_QUICK_CONTROLS_STYLE", style);
            return;
        }
    }
}

// Ubuntu Touch publishes its density as GRID_UNIT_PX (8 px per grid unit at
// scale 1). Its Mir client platform plugin already reports that density as
// the screen's devicePixelRatio, so Qt Quick (and the Suru style, whose grid
// unit is always 8 logical px) come out right with no help. Only when
// GRID_UNIT_PX is set but the platform did not apply it (another QPA plugin)
// is the missing factor added, by restarting once with QT_SCALE_FACTOR: it
// can only be set before QGuiApplication exists.
static void ensureGridUnitScale(const QGuiApplication &app, const QByteArrayList &args)
{
    bool ok = false;
    const int gu = qEnvironmentVariableIntValue("GRID_UNIT_PX", &ok);
    if (!ok || gu <= 0 || qEnvironmentVariableIsSet("QT_SCALE_FACTOR")
        || qEnvironmentVariableIsSet("YUMIBOARD_SCALED"))
        return;
    const QScreen *screen = app.primaryScreen();
    if (!screen)
        return;
    const double missing = gu / 8.0 / screen->devicePixelRatio();
    if (missing < 1.25)
        return;
    qputenv("QT_SCALE_FACTOR", QByteArray::number(missing));
    qputenv("YUMIBOARD_SCALED", "1");
    std::vector<char *> argv;
    for (const QByteArray &a : args)
        argv.push_back(const_cast<char *>(a.constData()));
    argv.push_back(nullptr);
    ::execv("/proc/self/exe", argv.data());
    // exec failed: carry on unscaled rather than not starting at all.
}

int main(int argc, char **argv)
{
    QByteArrayList originalArgs;
    for (int i = 0; i < argc; ++i)
        originalArgs << QByteArray(argv[i]);
    chooseControlsStyle();
    QGuiApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QGuiApplication app(argc, argv);
    ensureGridUnitScale(app, originalArgs);
    QGuiApplication::setApplicationName(QStringLiteral("yumiboard-settings"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("YumiBoard"));

    // <click>/bin/yumiboard-settings -> <click>/share/yumiboard
    const QString share = QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/../share/yumiboard")).canonicalPath();
    if (!share.isEmpty())
        Paths::setShareDirHint(share);

    Settings settings;
    ThemeStore themes(nullptr, true);
    PackManager packs(&settings);
    SetupHelper setup(&settings);
    // After an app update maliit-server still runs the old plugin until it
    // restarts; opening the app reloads it.
    QTimer::singleShot(500, &setup, [&setup] { setup.reloadIfStale(); });

    qmlRegisterType<KeyboardItem>("YumiBoard", 1, 0, "KeyboardItem");
    qmlRegisterUncreatableType<KeyboardController>("YumiBoard", 1, 0, "KeyboardController",
                                                   QStringLiteral("owned by KeyboardItem"));

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("kbdSettings"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("themeStore"), &themes);
    engine.rootContext()->setContextProperty(QStringLiteral("packManager"), &packs);
    engine.rootContext()->setContextProperty(QStringLiteral("setupHelper"), &setup);
    engine.rootContext()->setContextProperty(QStringLiteral("appVersion"), QStringLiteral(YUMIBOARD_VERSION));
    engine.rootContext()->setContextProperty(QStringLiteral("documentsDir"),
                                             QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));

    const QString startPage = qEnvironmentVariable("YUMIBOARD_START_PAGE"); // for screenshots/tests
    engine.rootContext()->setContextProperty(QStringLiteral("startPage"), startPage);

    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    // Testing aid: YUMIBOARD_SCREENSHOT=file.png saves the window and quits.
    const QString shot = qEnvironmentVariable("YUMIBOARD_SCREENSHOT");
    if (!shot.isEmpty()) {
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QTimer::singleShot(1500, &app, [win, shot] {
            if (win)
                win->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
