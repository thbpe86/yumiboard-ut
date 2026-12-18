#pragma once

#include <QString>

// Central place for every file-system location the keyboard uses.
//
// The plugin (inside maliit-server) and the settings app run in different
// processes and only share state through these files.
//
// Overrides (mainly for tests and the desktop preview):
//   YUMIBOARD_SHARE_DIR   bundled read-only data (themes, layouts, default packs)
//   YUMIBOARD_CONFIG_DIR  directory holding settings.ini
//   YUMIBOARD_DATA_DIR    user data (downloaded packs, user themes, user dictionary)
namespace Paths {

// Read-only bundled data directory. Call setShareDirHint() early from the
// plugin/app with a location derived from the binary's own path.
QString shareDir();
void setShareDirHint(const QString &dir);

QString configDir();
QString settingsFile();

QString dataDir();
QString userPacksDir();
QString userThemesDir();
QString userDictDir();
QString cacheDir();

QString bundledPacksDir();
QString bundledThemesDir();
QString bundledLayoutsDir();

// Ubuntu Touch exposes its density-independent unit through GRID_UNIT_PX
// (8 px at scale 1). Theme sizes are expressed in "dp" = grid unit / 8, in
// logical pixels: whatever density the screen's devicePixelRatio already
// applies is not applied again.
qreal dp(qreal value);
qreal dpScale();

} // namespace Paths
