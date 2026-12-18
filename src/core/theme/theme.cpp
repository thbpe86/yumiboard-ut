#include "theme.h"

#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

const QVector<Theme::Field> &Theme::schema()
{
    static const QVector<Field> s = {
        {QStringLiteral("background.color"), QStringLiteral("color"), QStringLiteral("Background"), QStringLiteral("Background")},
        {QStringLiteral("background.image"), QStringLiteral("image"), QStringLiteral("Background image"), QStringLiteral("Background")},
        {QStringLiteral("background.imageOpacity"), QStringLiteral("number"), QStringLiteral("Image opacity"), QStringLiteral("Background"), 0, 1, 0.05},

        {QStringLiteral("key.color"), QStringLiteral("color"), QStringLiteral("Key"), QStringLiteral("Keys")},
        {QStringLiteral("key.pressed"), QStringLiteral("color"), QStringLiteral("Key pressed"), QStringLiteral("Keys")},
        {QStringLiteral("key.text"), QStringLiteral("color"), QStringLiteral("Key label"), QStringLiteral("Keys")},
        {QStringLiteral("key.hint"), QStringLiteral("color"), QStringLiteral("Key hint"), QStringLiteral("Keys")},
        {QStringLiteral("key.border"), QStringLiteral("color"), QStringLiteral("Key border"), QStringLiteral("Keys")},
        {QStringLiteral("key.borderWidth"), QStringLiteral("number"), QStringLiteral("Border width"), QStringLiteral("Keys"), 0, 4, 0.5},
        {QStringLiteral("key.radius"), QStringLiteral("number"), QStringLiteral("Corner radius"), QStringLiteral("Keys"), 0, 24, 1},
        {QStringLiteral("key.shadow"), QStringLiteral("color"), QStringLiteral("Shadow"), QStringLiteral("Keys")},
        {QStringLiteral("key.shadowSize"), QStringLiteral("number"), QStringLiteral("Shadow size"), QStringLiteral("Keys"), 0, 6, 0.5},
        {QStringLiteral("key.gapH"), QStringLiteral("number"), QStringLiteral("Horizontal gap"), QStringLiteral("Keys"), 0, 16, 0.5},
        {QStringLiteral("key.gapV"), QStringLiteral("number"), QStringLiteral("Vertical gap"), QStringLiteral("Keys"), 0, 20, 0.5},

        {QStringLiteral("special.color"), QStringLiteral("color"), QStringLiteral("Function key"), QStringLiteral("Function keys")},
        {QStringLiteral("special.pressed"), QStringLiteral("color"), QStringLiteral("Function key pressed"), QStringLiteral("Function keys")},
        {QStringLiteral("special.text"), QStringLiteral("color"), QStringLiteral("Function key label"), QStringLiteral("Function keys")},
        {QStringLiteral("accent.color"), QStringLiteral("color"), QStringLiteral("Enter key"), QStringLiteral("Function keys")},
        {QStringLiteral("accent.pressed"), QStringLiteral("color"), QStringLiteral("Enter key pressed"), QStringLiteral("Function keys")},
        {QStringLiteral("accent.text"), QStringLiteral("color"), QStringLiteral("Enter key label"), QStringLiteral("Function keys")},

        {QStringLiteral("font.family"), QStringLiteral("string"), QStringLiteral("Font"), QStringLiteral("Text")},
        {QStringLiteral("font.scale"), QStringLiteral("number"), QStringLiteral("Label size"), QStringLiteral("Text"), 0.25, 0.7, 0.01},
        {QStringLiteral("font.bold"), QStringLiteral("bool"), QStringLiteral("Bold labels"), QStringLiteral("Text")},

        {QStringLiteral("popup.color"), QStringLiteral("color"), QStringLiteral("Popup"), QStringLiteral("Popups")},
        {QStringLiteral("popup.text"), QStringLiteral("color"), QStringLiteral("Popup label"), QStringLiteral("Popups")},
        {QStringLiteral("popup.selected"), QStringLiteral("color"), QStringLiteral("Popup selection"), QStringLiteral("Popups")},
        {QStringLiteral("popup.selectedText"), QStringLiteral("color"), QStringLiteral("Popup selected label"), QStringLiteral("Popups")},

        {QStringLiteral("suggestions.background"), QStringLiteral("color"), QStringLiteral("Suggestion bar"), QStringLiteral("Suggestions")},
        {QStringLiteral("suggestions.text"), QStringLiteral("color"), QStringLiteral("Suggestion text"), QStringLiteral("Suggestions")},
        {QStringLiteral("suggestions.highlight"), QStringLiteral("color"), QStringLiteral("Autocorrect highlight"), QStringLiteral("Suggestions")},
        {QStringLiteral("suggestions.divider"), QStringLiteral("color"), QStringLiteral("Divider"), QStringLiteral("Suggestions")},

        {QStringLiteral("trail.color"), QStringLiteral("color"), QStringLiteral("Swipe trail"), QStringLiteral("Swipe")},
        {QStringLiteral("trail.width"), QStringLiteral("number"), QStringLiteral("Trail width"), QStringLiteral("Swipe"), 1, 16, 0.5},
    };
    return s;
}

const QVariantMap &Theme::defaults()
{
    // Defaults = "Suru Light".
    static const QVariantMap d = {
        {QStringLiteral("background.color"), QStringLiteral("#ffe6e6e6")},
        {QStringLiteral("background.image"), QString()},
        {QStringLiteral("background.imageOpacity"), 1.0},
        {QStringLiteral("key.color"), QStringLiteral("#ffffffff")},
        {QStringLiteral("key.pressed"), QStringLiteral("#ffcdcdcd")},
        {QStringLiteral("key.text"), QStringLiteral("#ff111111")},
        {QStringLiteral("key.hint"), QStringLiteral("#ff8a8a8a")},
        {QStringLiteral("key.border"), QStringLiteral("#00000000")},
        {QStringLiteral("key.borderWidth"), 0.0},
        {QStringLiteral("key.radius"), 5.0},
        {QStringLiteral("key.shadow"), QStringLiteral("#40000000")},
        {QStringLiteral("key.shadowSize"), 1.0},
        {QStringLiteral("key.gapH"), 5.0},
        {QStringLiteral("key.gapV"), 8.0},
        {QStringLiteral("special.color"), QStringLiteral("#ffc9c9c9")},
        {QStringLiteral("special.pressed"), QStringLiteral("#ffadadad")},
        {QStringLiteral("special.text"), QStringLiteral("#ff111111")},
        {QStringLiteral("accent.color"), QStringLiteral("#ffe95420")},
        {QStringLiteral("accent.pressed"), QStringLiteral("#ffc2410f")},
        {QStringLiteral("accent.text"), QStringLiteral("#ffffffff")},
        {QStringLiteral("font.family"), QStringLiteral("Ubuntu")},
        {QStringLiteral("font.scale"), 0.42},
        {QStringLiteral("font.bold"), false},
        {QStringLiteral("popup.color"), QStringLiteral("#ffffffff")},
        {QStringLiteral("popup.text"), QStringLiteral("#ff111111")},
        {QStringLiteral("popup.selected"), QStringLiteral("#ffe95420")},
        {QStringLiteral("popup.selectedText"), QStringLiteral("#ffffffff")},
        {QStringLiteral("suggestions.background"), QStringLiteral("#ffe6e6e6")},
        {QStringLiteral("suggestions.text"), QStringLiteral("#ff333333")},
        {QStringLiteral("suggestions.highlight"), QStringLiteral("#ffe95420")},
        {QStringLiteral("suggestions.divider"), QStringLiteral("#ffc4c4c4")},
        {QStringLiteral("trail.color"), QStringLiteral("#ffe95420")},
        {QStringLiteral("trail.width"), 6.0},
    };
    return d;
}

static QString fieldType(const QString &key)
{
    for (const Theme::Field &f : Theme::schema()) {
        if (f.key == key)
            return f.type;
    }
    return QString();
}

static QVariant sanitize(const QString &key, const QVariant &v)
{
    const QString type = fieldType(key);
    if (type == QLatin1String("color")) {
        const QColor c(v.toString());
        return c.isValid() ? QVariant(c.name(QColor::HexArgb)) : QVariant();
    }
    if (type == QLatin1String("number")) {
        bool ok = false;
        double d = v.toDouble(&ok);
        if (!ok)
            return QVariant();
        for (const Theme::Field &f : Theme::schema()) {
            if (f.key == key && f.max > f.min)
                d = qBound(f.min, d, f.max);
        }
        return d;
    }
    if (type == QLatin1String("bool"))
        return v.toBool();
    if (type == QLatin1String("string") || type == QLatin1String("image"))
        return v.toString();
    return QVariant();
}

Theme Theme::fromJson(const QJsonObject &obj)
{
    Theme t;
    t.id = obj.value(QStringLiteral("id")).toString();
    t.name = obj.value(QStringLiteral("name")).toString(t.id);
    t.author = obj.value(QStringLiteral("author")).toString();
    t.dark = obj.value(QStringLiteral("dark")).toBool();
    for (auto g = obj.begin(); g != obj.end(); ++g) {
        if (!g.value().isObject())
            continue;
        const QJsonObject group = g.value().toObject();
        for (auto f = group.begin(); f != group.end(); ++f) {
            const QString key = g.key() + QLatin1Char('.') + f.key();
            const QVariant v = sanitize(key, f.value().toVariant());
            if (v.isValid())
                t.m_values.insert(key, v);
        }
    }
    return t;
}

Theme Theme::load(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return Theme();
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!doc.isObject()) {
        if (error)
            *error = pe.errorString();
        return Theme();
    }
    return fromJson(doc.object());
}

QJsonObject Theme::toJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("id"), id);
    root.insert(QStringLiteral("name"), name);
    if (!author.isEmpty())
        root.insert(QStringLiteral("author"), author);
    root.insert(QStringLiteral("dark"), dark);
    QHash<QString, QJsonObject> groups;
    for (const Field &f : schema()) {
        const int dot = f.key.indexOf(QLatin1Char('.'));
        groups[f.key.left(dot)].insert(f.key.mid(dot + 1), QJsonValue::fromVariant(value(f.key)));
    }
    for (auto it = groups.cbegin(); it != groups.cend(); ++it)
        root.insert(it.key(), it.value());
    return root;
}

bool Theme::save(const QString &path, QString *error) const
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}

QVariant Theme::value(const QString &key) const
{
    auto it = m_values.constFind(key);
    return it != m_values.cend() ? it.value() : defaults().value(key);
}

void Theme::setValue(const QString &key, const QVariant &v)
{
    const QVariant s = sanitize(key, v);
    if (s.isValid())
        m_values.insert(key, s);
}

QColor Theme::color(const QString &key) const
{
    return QColor(value(key).toString());
}

qreal Theme::number(const QString &key) const
{
    return value(key).toDouble();
}

QString Theme::string(const QString &key) const
{
    return value(key).toString();
}

bool Theme::flag(const QString &key) const
{
    return value(key).toBool();
}

QString Theme::slugify(const QString &name)
{
    QString s = name.toLower().trimmed();
    s.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
    s.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    if (s.isEmpty())
        s = QStringLiteral("theme");
    return s.left(40);
}
