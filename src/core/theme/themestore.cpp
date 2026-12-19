#include "themestore.h"
#include "paths.h"

#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSettings>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QUrl>

ThemeStore::ThemeStore(QObject *parent, bool watch)
    : QObject(parent)
{
    if (watch) {
        m_watcher = new QFileSystemWatcher(this);
        m_watcher->addPath(Paths::userThemesDir());
        connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &ThemeStore::bump);
        const QString sys = QFileInfo(systemThemeFile()).absolutePath();
        if (QFileInfo::exists(sys))
            m_watcher->addPath(sys); // the file is replaced on change: watch its folder
    }
}

QString ThemeStore::systemThemeFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
           + QStringLiteral("/lomiri-ui-toolkit/theme.ini");
}

bool ThemeStore::systemPrefersDark()
{
    const QString path = systemThemeFile();
    if (!QFileInfo::exists(path))
        return false;
    QSettings s(path, QSettings::IniFormat);
    return s.value(QStringLiteral("theme")).toString().contains(QLatin1String("Dark"));
}

void ThemeStore::bump()
{
    ++m_revision;
    Q_EMIT changed();
}

static QVector<Theme> loadDir(const QString &dir, bool builtin)
{
    QVector<Theme> out;
    const QFileInfoList files = QDir(dir).entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    for (const QFileInfo &fi : files) {
        Theme t = Theme::load(fi.absoluteFilePath());
        if (t.id.isEmpty())
            t.id = fi.completeBaseName();
        if (t.id != fi.completeBaseName())
            continue; // the id must match the file name so lookups are O(1)
        t.builtin = builtin;
        out.append(t);
    }
    return out;
}

QVector<Theme> ThemeStore::all() const
{
    QVector<Theme> out = loadDir(Paths::bundledThemesDir(), true);
    const QVector<Theme> user = loadDir(Paths::userThemesDir(), false);
    for (const Theme &t : user) {
        bool replaced = false;
        for (Theme &b : out) {
            if (b.id == t.id) {
                b = t;
                replaced = true;
            }
        }
        if (!replaced)
            out.append(t);
    }
    return out;
}

Theme ThemeStore::theme(const QString &id) const
{
    const QString user = Paths::userThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json");
    if (!id.isEmpty() && QFileInfo::exists(user)) {
        Theme t = Theme::load(user);
        t.id = id;
        return t;
    }
    const QString bundled = Paths::bundledThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json");
    if (!id.isEmpty() && QFileInfo::exists(bundled)) {
        Theme t = Theme::load(bundled);
        t.id = id;
        t.builtin = true;
        return t;
    }
    Theme t;
    t.id = QStringLiteral("suru-light");
    t.name = QStringLiteral("Suru Light");
    t.builtin = true;
    return t;
}

bool ThemeStore::contains(const QString &id) const
{
    return QFileInfo::exists(Paths::userThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json"))
        || QFileInfo::exists(Paths::bundledThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json"));
}

bool ThemeStore::isBuiltin(const QString &id) const
{
    return !QFileInfo::exists(Paths::userThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json"))
        && QFileInfo::exists(Paths::bundledThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json"));
}

QVariantMap ThemeStore::info(const QString &id) const
{
    const Theme t = theme(id);
    return {
        {QStringLiteral("id"), t.id},
        {QStringLiteral("name"), t.name},
        {QStringLiteral("builtin"), isBuiltin(t.id)},
        {QStringLiteral("dark"), t.dark},
        {QStringLiteral("background"), t.color(QStringLiteral("background.color"))},
        {QStringLiteral("key"), t.color(QStringLiteral("key.color"))},
        {QStringLiteral("special"), t.color(QStringLiteral("special.color"))},
        {QStringLiteral("accent"), t.color(QStringLiteral("accent.color"))},
        {QStringLiteral("text"), t.color(QStringLiteral("key.text"))},
    };
}

QVariantList ThemeStore::themes() const
{
    QVariantList out;
    for (const Theme &t : all())
        out.append(info(t.id));
    return out;
}

QVariantMap ThemeStore::values(const QString &id) const
{
    const Theme t = theme(id);
    QVariantMap m;
    for (const Theme::Field &f : Theme::schema())
        m.insert(f.key, t.value(f.key));
    return m;
}

QVariantList ThemeStore::schema() const
{
    QVariantList out;
    for (const Theme::Field &f : Theme::schema()) {
        out.append(QVariantMap{
            {QStringLiteral("key"), f.key},
            {QStringLiteral("type"), f.type},
            {QStringLiteral("label"), f.label},
            {QStringLiteral("group"), f.group},
            {QStringLiteral("min"), f.min},
            {QStringLiteral("max"), f.max},
            {QStringLiteral("step"), f.step},
        });
    }
    return out;
}

QString ThemeStore::uniqueId(const QString &name) const
{
    const QString base = Theme::slugify(name);
    QString id = base;
    for (int i = 2; contains(id); ++i)
        id = base + QLatin1Char('-') + QString::number(i);
    return id;
}

QString ThemeStore::save(const QString &id0, const QString &name, bool dark, const QVariantMap &values)
{
    // Built-in themes are never overwritten: editing one saves a copy.
    QString id = id0;
    if (id.isEmpty() || isBuiltin(id))
        id = uniqueId(name.isEmpty() ? id0 : name);
    Theme t;
    t.id = id;
    t.name = name.isEmpty() ? id : name;
    t.dark = dark;
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        t.setValue(it.key(), it.value());
    if (!t.save(Paths::userThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json")))
        return QString();
    bump();
    return id;
}

QString ThemeStore::duplicate(const QString &id, const QString &newName)
{
    const Theme src = theme(id);
    return save(QString(), newName.isEmpty() ? src.name + QStringLiteral(" copy") : newName, src.dark,
                src.values());
}

bool ThemeStore::remove(const QString &id)
{
    if (isBuiltin(id))
        return false;
    const bool ok = QFile::remove(Paths::userThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json"));
    if (ok)
        bump();
    return ok;
}

QString ThemeStore::exportTheme(const QString &id, const QString &path0) const
{
    QString path = path0.startsWith(QLatin1String("file:")) ? QUrl(path0).toLocalFile() : path0;
    if (QFileInfo(path).isDir() || path.isEmpty())
        path = QDir(path.isEmpty() ? QDir::homePath() : path).filePath(id + QStringLiteral(".json"));
    Theme t = theme(id);
    t.builtin = false;
    return t.save(path) ? path : QString();
}

QString ThemeStore::importTheme(const QString &pathOrUrl)
{
    const QString path = pathOrUrl.startsWith(QLatin1String("file:")) ? QUrl(pathOrUrl).toLocalFile() : pathOrUrl;
    QString error;
    Theme t = Theme::load(path, &error);
    if (!error.isEmpty())
        return QString();
    if (t.name.isEmpty())
        t.name = QFileInfo(path).completeBaseName();
    return save(uniqueId(t.name), t.name, t.dark, t.values());
}
