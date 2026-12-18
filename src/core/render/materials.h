#pragma once

#include <QColor>
#include <QRectF>
#include <QSGGeometry>
#include <QSGMaterial>
#include <QSGTexture>
#include <QVector>

// Two custom scene-graph materials. Each draws any number of quads in a
// single draw call, which is what keeps the whole keyboard at 2-3 batches.

// ---- Rounded rectangles (keys, shadows, popups, bars) ----------------------
// The fragment shader evaluates a signed distance field, so corners, borders
// and soft shadows are resolution independent and anti-aliased.
struct RectVertex {
    float x, y;        // position (item coordinates)
    float lx, ly;      // position relative to the rect centre
    float hw, hh;      // half size of the rect
    float radius, soft, border, pad;
    quint8 r, g, b, a;     // fill (premultiplied in the shader)
    quint8 br, bg, bb, ba; // border
};

class RoundedRectMaterial : public QSGMaterial
{
public:
    RoundedRectMaterial();
    QSGMaterialType *type() const override;
    QSGMaterialShader *createShader() const override;
    int compare(const QSGMaterial *other) const override;
    static const QSGGeometry::AttributeSet &attributes();
};

// Appends quads to a vertex/index buffer pair.
class RectBatch
{
public:
    void clear() { m_vertices.clear(); m_indices.clear(); }
    // `soft` is the anti-aliasing / blur half-width in item units.
    void add(const QRectF &r, qreal radius, const QColor &fill, qreal soft,
             qreal border = 0, const QColor &borderColor = Qt::transparent, qreal opacity = 1.0);
    bool isEmpty() const { return m_vertices.isEmpty(); }
    // Copies into `g` (resizing it).
    void upload(QSGGeometry *g) const;

private:
    QVector<RectVertex> m_vertices;
    QVector<quint16> m_indices;
};

// ---- Textured, tinted quads (labels from the glyph atlas) ------------------
struct TextVertex {
    float x, y;
    float u, v;
    quint8 r, g, b, a;
};

class TextMaterial : public QSGMaterial
{
public:
    TextMaterial();
    QSGMaterialType *type() const override;
    QSGMaterialShader *createShader() const override;
    int compare(const QSGMaterial *other) const override;
    static const QSGGeometry::AttributeSet &attributes();

    QSGTexture *texture = nullptr; // not owned
};

class TextBatch
{
public:
    void clear() { m_vertices.clear(); m_indices.clear(); }
    void add(const QRectF &r, const QRectF &uv, const QColor &color, qreal opacity = 1.0);
    bool isEmpty() const { return m_vertices.isEmpty(); }
    void upload(QSGGeometry *g) const;

private:
    QVector<TextVertex> m_vertices;
    QVector<quint16> m_indices;
};
