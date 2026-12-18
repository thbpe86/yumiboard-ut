#include "glyphatlas.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QtMath>
#include <algorithm>

QString GlyphAtlas::textKey(const QString &text, const QFont &font)
{
    return QStringLiteral("t%1|%2|%3|").arg(font.pixelSize()).arg(font.bold() ? 1 : 0).arg(font.family()) + text;
}

QString GlyphAtlas::iconKey(Icon icon, qreal size)
{
    return QStringLiteral("i%1|%2").arg(int(icon)).arg(qRound(size * 4));
}

void GlyphAtlas::begin(qreal dpr)
{
    m_dpr = qMax<qreal>(1.0, dpr);
    m_pending.clear();
    m_entries.clear();
}

QString GlyphAtlas::addText(const QString &text, const QFont &font)
{
    const QString key = textKey(text, font);
    for (const Pending &p : qAsConst(m_pending)) {
        if (p.key == key)
            return key;
    }
    const QFontMetricsF fm(font);
    Pending p;
    p.key = key;
    p.text = text;
    p.font = font;
    p.size = QSizeF(qMax<qreal>(1, fm.horizontalAdvance(text)) + 2, fm.ascent() + fm.descent() + 2);
    m_pending.append(p);
    return key;
}

QString GlyphAtlas::addIcon(Icon icon, qreal size)
{
    const QString key = iconKey(icon, size);
    for (const Pending &p : qAsConst(m_pending)) {
        if (p.key == key)
            return key;
    }
    Pending p;
    p.key = key;
    p.isIcon = true;
    p.icon = icon;
    p.size = QSizeF(size, size);
    m_pending.append(p);
    return key;
}

void GlyphAtlas::finish()
{
    // Shelf packing, tallest first.
    QVector<int> order(m_pending.size());
    for (int i = 0; i < order.size(); ++i)
        order[i] = i;
    std::sort(order.begin(), order.end(), [this](int a, int b) {
        return m_pending[a].size.height() > m_pending[b].size.height();
    });

    const int pad = 2;
    qreal area = 0;
    for (const Pending &p : qAsConst(m_pending))
        area += (p.size.width() * m_dpr + pad) * (p.size.height() * m_dpr + pad);
    int width = 256;
    while (width * width < area * 1.3 && width < 4096)
        width *= 2;

    struct Placed { int x, y, w, h; };
    QVector<Placed> placed(m_pending.size());
    int x = pad, y = pad, shelfH = 0;
    for (int i : order) {
        const Pending &p = m_pending[i];
        const int w = qCeil(p.size.width() * m_dpr), h = qCeil(p.size.height() * m_dpr);
        if (x + w + pad > width) {
            x = pad;
            y += shelfH + pad;
            shelfH = 0;
        }
        placed[i] = {x, y, w, h};
        x += w + pad;
        shelfH = qMax(shelfH, h);
    }
    int height = 1;
    while (height < y + shelfH + pad)
        height *= 2;

    m_image = QImage(width, qMax(height, 16), QImage::Format_ARGB32_Premultiplied);
    m_image.fill(Qt::transparent);
    QPainter painter(&m_image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    for (int i = 0; i < m_pending.size(); ++i) {
        const Pending &p = m_pending[i];
        const Placed &pl = placed[i];
        painter.save();
        painter.translate(pl.x, pl.y);
        painter.scale(m_dpr, m_dpr);
        if (p.isIcon) {
            paintIcon(painter, p.icon, QRectF(QPointF(0, 0), p.size));
        } else {
            painter.setFont(p.font);
            painter.setPen(Qt::white);
            const QFontMetricsF fm(p.font);
            painter.drawText(QPointF(1, 1 + fm.ascent()), p.text);
        }
        painter.restore();
        Entry e;
        e.uv = QRectF(qreal(pl.x) / width, qreal(pl.y) / m_image.height(),
                      qreal(pl.w) / width, qreal(pl.h) / m_image.height());
        e.size = QSizeF(pl.w / m_dpr, pl.h / m_dpr);
        m_entries.insert(p.key, e);
    }
    painter.end();
    m_pending.clear();
    ++m_version;
}

const GlyphAtlas::Entry *GlyphAtlas::find(const QString &key) const
{
    auto it = m_entries.constFind(key);
    return it == m_entries.cend() ? nullptr : &it.value();
}
