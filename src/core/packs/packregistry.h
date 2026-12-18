#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

// A language pack on disk:
//   <dir>/manifest.json
//   <dir>/layouts/<layout>.json
//   <dir>/words.tkd
//
// manifest.json:
// { "id": "de", "name": "German", "nativeName": "Deutsch", "version": 3,
//   "layouts": [{"id": "qwertz", "name": "QWERTZ", "file": "layouts/qwertz.json"}],
//   "defaultLayout": "qwertz",
//   "dictionary": "words.tkd",
//   "license": "...", "sources": [{"name": ..., "url": ..., "license": ...}] }
struct PackLayoutInfo {
    QString id;
    QString name;
    QString file; // absolute path
};

struct PackInfo {
    QString id;
    QString name;
    QString nativeName;
    int version = 0;
    QString dir;
    QString dictionary;   // absolute path, may not exist
    QVector<PackLayoutInfo> layouts;
    QString defaultLayout;
    QString license;
    QVariantList sources;
    bool builtin = false;

    bool isValid() const { return !id.isEmpty() && !layouts.isEmpty(); }
    QString layoutFile(const QString &layoutId) const;
    QVariantMap toVariant() const;
};

namespace PackRegistry {

PackInfo readManifest(const QString &dir, QString *error = nullptr);

// Installed packs (user packs shadow bundled packs with a lower version).
QVector<PackInfo> installed();
PackInfo find(const QString &id);

} // namespace PackRegistry
