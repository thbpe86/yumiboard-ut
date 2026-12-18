#include "icons.h"

#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace {

QPainterPath shiftArrow(const QRectF &r)
{
    // Outline of an upward arrow with a stem.
    const qreal w = r.width(), h = r.height();
    const qreal cx = r.center().x();
    QPainterPath p;
    p.moveTo(cx, r.top());
    p.lineTo(r.left() + w * 0.06, r.top() + h * 0.52);
    p.lineTo(cx - w * 0.22, r.top() + h * 0.52);
    p.lineTo(cx - w * 0.22, r.bottom() - h * 0.12);
    p.lineTo(cx + w * 0.22, r.bottom() - h * 0.12);
    p.lineTo(cx + w * 0.22, r.top() + h * 0.52);
    p.lineTo(r.right() - w * 0.06, r.top() + h * 0.52);
    p.closeSubpath();
    return p;
}

} // namespace

void paintIcon(QPainter &p, Icon icon, const QRectF &r0)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = r0.adjusted(r0.width() * 0.08, r0.height() * 0.08, -r0.width() * 0.08, -r0.height() * 0.08);
    const qreal sw = qMax<qreal>(1.0, r.width() * 0.085);
    QPen pen(Qt::white, sw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    const qreal w = r.width(), h = r.height();

    switch (icon) {
    case Icon::Shift:
        p.drawPath(shiftArrow(r.adjusted(sw / 2, sw / 2, -sw / 2, -sw / 2)));
        break;
    case Icon::ShiftOn:
        p.setBrush(Qt::white);
        p.drawPath(shiftArrow(r.adjusted(sw / 2, sw / 2, -sw / 2, -sw / 2)));
        break;
    case Icon::CapsLock: {
        p.setBrush(Qt::white);
        const QRectF a(r.left(), r.top(), w, h * 0.78);
        p.drawPath(shiftArrow(a.adjusted(sw / 2, sw / 2, -sw / 2, -sw / 2)));
        p.drawRect(QRectF(r.center().x() - w * 0.22, r.bottom() - sw * 1.2, w * 0.44, sw));
        break;
    }
    case Icon::Backspace: {
        QPainterPath path;
        const qreal top = r.top() + h * 0.18, bottom = r.bottom() - h * 0.18;
        path.moveTo(r.left() + w * 0.04, r.center().y());
        path.lineTo(r.left() + w * 0.32, top);
        path.lineTo(r.right() - w * 0.02, top);
        path.lineTo(r.right() - w * 0.02, bottom);
        path.lineTo(r.left() + w * 0.32, bottom);
        path.closeSubpath();
        p.drawPath(path);
        const qreal cx = r.left() + w * 0.62, cy = r.center().y(), s = h * 0.15;
        p.drawLine(QPointF(cx - s, cy - s), QPointF(cx + s, cy + s));
        p.drawLine(QPointF(cx - s, cy + s), QPointF(cx + s, cy - s));
        break;
    }
    case Icon::Enter: {
        QPainterPath path;
        const qreal y = r.top() + h * 0.62;
        path.moveTo(r.right() - w * 0.12, r.top() + h * 0.18);
        path.lineTo(r.right() - w * 0.12, y);
        path.lineTo(r.left() + w * 0.12, y);
        p.drawPath(path);
        const qreal s = h * 0.2;
        p.drawLine(QPointF(r.left() + w * 0.12, y), QPointF(r.left() + w * 0.12 + s, y - s));
        p.drawLine(QPointF(r.left() + w * 0.12, y), QPointF(r.left() + w * 0.12 + s, y + s));
        break;
    }
    case Icon::Tab: {
        const qreal y = r.center().y(), s = h * 0.2;
        const qreal x1 = r.left() + w * 0.1, x2 = r.right() - w * 0.22;
        p.drawLine(QPointF(x1, y), QPointF(x2, y));
        p.drawLine(QPointF(x2, y), QPointF(x2 - s, y - s));
        p.drawLine(QPointF(x2, y), QPointF(x2 - s, y + s));
        p.drawLine(QPointF(r.right() - w * 0.1, y - h * 0.28), QPointF(r.right() - w * 0.1, y + h * 0.28));
        break;
    }
    case Icon::Globe: {
        const QRectF c = r.adjusted(sw / 2, sw / 2, -sw / 2, -sw / 2);
        p.drawEllipse(c);
        p.drawEllipse(QRectF(c.center().x() - c.width() * 0.22, c.top(), c.width() * 0.44, c.height()));
        p.drawLine(QPointF(c.left(), c.center().y()), QPointF(c.right(), c.center().y()));
        p.drawLine(QPointF(c.center().x(), c.top()), QPointF(c.center().x(), c.bottom()));
        break;
    }
    case Icon::Settings: {
        const QPointF c = r.center();
        const qreal ro = qMin(w, h) * 0.46, ri = ro * 0.72;
        QPainterPath gear;
        const int teeth = 8;
        for (int i = 0; i < teeth * 2; ++i) {
            const qreal a0 = (i - 0.25) * M_PI / teeth, a1 = (i + 0.25) * M_PI / teeth;
            const qreal rr = (i % 2 == 0) ? ro : ri;
            const QPointF p0 = c + QPointF(qCos(a0), qSin(a0)) * rr;
            const QPointF p1 = c + QPointF(qCos(a1), qSin(a1)) * rr;
            if (i == 0)
                gear.moveTo(p0);
            else
                gear.lineTo(p0);
            gear.lineTo(p1);
        }
        gear.closeSubpath();
        p.drawPath(gear);
        p.drawEllipse(c, ro * 0.32, ro * 0.32);
        break;
    }
    case Icon::Resize: {
        const qreal cx = r.center().x(), s = w * 0.18;
        p.drawLine(QPointF(cx, r.top()), QPointF(cx, r.bottom()));
        p.drawLine(QPointF(cx, r.top()), QPointF(cx - s, r.top() + s));
        p.drawLine(QPointF(cx, r.top()), QPointF(cx + s, r.top() + s));
        p.drawLine(QPointF(cx, r.bottom()), QPointF(cx - s, r.bottom() - s));
        p.drawLine(QPointF(cx, r.bottom()), QPointF(cx + s, r.bottom() - s));
        const qreal cy = r.center().y();
        p.drawLine(QPointF(r.left(), cy), QPointF(r.right(), cy));
        p.drawLine(QPointF(r.left(), cy), QPointF(r.left() + s, cy - s));
        p.drawLine(QPointF(r.left(), cy), QPointF(r.left() + s, cy + s));
        p.drawLine(QPointF(r.right(), cy), QPointF(r.right() - s, cy - s));
        p.drawLine(QPointF(r.right(), cy), QPointF(r.right() - s, cy + s));
        break;
    }
    case Icon::Hide: {
        // Chevron down below a small keyboard grid.
        const QRectF kb(r.left(), r.top(), w, h * 0.55);
        p.drawRoundedRect(kb.adjusted(sw / 2, sw / 2, -sw / 2, -sw / 2), sw, sw);
        const qreal cx = r.center().x(), y = r.bottom() - h * 0.08, s = w * 0.18;
        p.drawLine(QPointF(cx - s, y - s), QPointF(cx, y));
        p.drawLine(QPointF(cx, y), QPointF(cx + s, y - s));
        break;
    }
    case Icon::Check: {
        QPainterPath path;
        path.moveTo(r.left() + w * 0.12, r.top() + h * 0.55);
        path.lineTo(r.left() + w * 0.4, r.bottom() - h * 0.18);
        path.lineTo(r.right() - w * 0.1, r.top() + h * 0.2);
        pen.setWidthF(sw * 1.4);
        p.setPen(pen);
        p.drawPath(path);
        break;
    }
    }
    p.restore();
}
