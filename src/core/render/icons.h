#pragma once

#include <QRectF>

class QPainter;

// Vector icons for function keys, painted (white) into the glyph atlas so no
// icon font or image assets are needed and they scale to any density.
enum class Icon {
    Shift,
    ShiftOn,
    CapsLock,
    Backspace,
    Enter,
    Tab,
    Globe,
    Settings,
    Resize,
    Hide,
    Check,
};

void paintIcon(QPainter &p, Icon icon, const QRectF &r);
