#pragma once

#include "icons.h"

#include <QFont>
#include <QHash>
#include <QImage>
#include <QRectF>
#include <QVector>

// Pre-rendered labels/icons packed into one alpha texture.
//
// Built on the GUI thread (KeyboardItem::updatePolish) whenever the layer,
// theme or size changes – never per keystroke – then uploaded once. Entries
// are white; the shader tints them per vertex, so pressed/hint/shift colour
// changes cost nothing.
class GlyphAtlas
{
public:
    struct Entry {
        QRectF uv;     // normalised texture coordinates
        QSizeF size;   // size in item units
    };

    void begin(qreal devicePixelRatio);
    // Returns the lookup key. Same text+font is stored once.
    QString addText(const QString &text, const QFont &font);
    QString addIcon(Icon icon, qreal size);
    void finish();

    const Entry *find(const QString &key) const;
    const QImage &image() const { return m_image; }
    int version() const { return m_version; }
    bool isEmpty() const { return m_entries.isEmpty(); }

    static QString textKey(const QString &text, const QFont &font);
    static QString iconKey(Icon icon, qreal size);

private:
    struct Pending {
        QString key;
        QString text;
        QFont font;
        bool isIcon = false;
        Icon icon = Icon::Shift;
        QSizeF size;      // item units
    };
    qreal m_dpr = 1;
    QVector<Pending> m_pending;
    QHash<QString, Entry> m_entries;
    QImage m_image;
    int m_version = 0;
};
