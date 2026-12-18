#pragma once

#include <QColor>
#include <QJsonObject>
#include <QString>
#include <QVariantMap>
#include <QVector>

// A keyboard theme. Values are stored flat ("key.color", "trail.width", ...)
// so the on-phone editor can edit any field generically from the schema; the
// JSON file groups them by prefix:
//
// { "id": "ocean", "name": "Ocean", "dark": true,
//   "background": { "color": "#0B2E40", "image": "" },
//   "key": { "color": "#134B66", "radius": 6, ... }, ... }
//
// Sizes are in dp (scaled by GRID_UNIT_PX / 8 on the device).
class Theme
{
public:
    struct Field {
        QString key;    // flat key, e.g. "key.color"
        QString type;   // color | number | bool | string | image
        QString label;
        QString group;
        double min = 0;
        double max = 0;
        double step = 1;
    };
    static const QVector<Field> &schema();
    static const QVariantMap &defaults();

    static Theme fromJson(const QJsonObject &obj);
    static Theme load(const QString &path, QString *error = nullptr);
    QJsonObject toJson() const;
    bool save(const QString &path, QString *error = nullptr) const;

    QString id;
    QString name;
    QString author;
    bool dark = false;
    bool builtin = false;

    QVariant value(const QString &key) const;
    void setValue(const QString &key, const QVariant &v);
    QVariantMap values() const { return m_values; }

    QColor color(const QString &key) const;
    qreal number(const QString &key) const;
    QString string(const QString &key) const;
    bool flag(const QString &key) const;

    // Turn arbitrary text into a safe theme id.
    static QString slugify(const QString &name);

private:
    QVariantMap m_values;
};
