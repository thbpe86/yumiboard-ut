#include "packregistry.h"
#include "paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

QString PackInfo::layoutFile(const QString &layoutId) const
{
    for (const PackLayoutInfo &l : layouts) {
        if (l.id == layoutId)
            return l.file;
    }
    for (const PackLayoutInfo &l : layouts) {
        if (l.id == defaultLayout)
            return l.file;
    }
    return layouts.isEmpty() ? QString() : layouts.first().file;
}

QVariantMap PackInfo::toVariant() const
{
    QVariantList ls;
    for (const PackLayoutInfo &l : layouts)
        ls.append(QVariantMap{{QStringLiteral("id"), l.id}, {QStringLiteral("name"), l.name}});
    return {
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("nativeName"), nativeName},
        {QStringLiteral("version"), version},
        {QStringLiteral("layouts"), ls},
        {QStringLiteral("defaultLayout"), defaultLayout},
        {QStringLiteral("hasDictionary"), QFileInfo::exists(dictionary)},
        {QStringLiteral("license"), license},
        {QStringLiteral("sources"), sources},
        {QStringLiteral("builtin"), builtin},
    };
}

namespace PackRegistry {

static bool safeRelative(const QString &rel)
{
    return !rel.isEmpty() && !QDir::isAbsolutePath(rel) && !rel.contains(QLatin1String(".."));
}

PackInfo readManifest(const QString &dir, QString *error)
{
    PackInfo p;
    QFile f(dir + QStringLiteral("/manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return p;
    }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    p.id = o.value(QStringLiteral("id")).toString();
    p.name = o.value(QStringLiteral("name")).toString(p.id);
    p.nativeName = o.value(QStringLiteral("nativeName")).toString(p.name);
    p.version = o.value(QStringLiteral("version")).toInt();
    p.dir = dir;
    const QString dict = o.value(QStringLiteral("dictionary")).toString();
    if (safeRelative(dict))
        p.dictionary = dir + QLatin1Char('/') + dict;
    for (const QJsonValue &lv : o.value(QStringLiteral("layouts")).toArray()) {
        const QJsonObject lo = lv.toObject();
        PackLayoutInfo l;
        l.id = lo.value(QStringLiteral("id")).toString();
        l.name = lo.value(QStringLiteral("name")).toString(l.id);
        const QString file = lo.value(QStringLiteral("file")).toString();
        if (l.id.isEmpty() || !safeRelative(file))
            continue;
        l.file = dir + QLatin1Char('/') + file;
        p.layouts.append(l);
    }
    p.defaultLayout = o.value(QStringLiteral("defaultLayout")).toString();
    if (p.defaultLayout.isEmpty() && !p.layouts.isEmpty())
        p.defaultLayout = p.layouts.first().id;
    p.license = o.value(QStringLiteral("license")).toString();
    p.sources = o.value(QStringLiteral("sources")).toArray().toVariantList();
    if (!p.isValid() && error)
        *error = QStringLiteral("invalid manifest");
    return p;
}

static void scan(const QString &root, bool builtin, QVector<PackInfo> &out)
{
    const QFileInfoList dirs = QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &d : dirs) {
        PackInfo p = readManifest(d.absoluteFilePath());
        if (!p.isValid() || p.id != d.fileName())
            continue;
        p.builtin = builtin;
        bool merged = false;
        for (PackInfo &e : out) {
            if (e.id == p.id) {
                if (p.version >= e.version)
                    e = p;
                merged = true;
            }
        }
        if (!merged)
            out.append(p);
    }
}

QVector<PackInfo> installed()
{
    QVector<PackInfo> out;
    scan(Paths::bundledPacksDir(), true, out);
    scan(Paths::userPacksDir(), false, out);
    return out;
}

PackInfo find(const QString &id)
{
    for (const PackInfo &p : installed()) {
        if (p.id == id)
            return p;
    }
    return PackInfo();
}

} // namespace PackRegistry
