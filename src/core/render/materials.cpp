#include "materials.h"

#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QSGMaterialShader>
#include <cstring>

namespace {

// ---------------------------------------------------------------------------
// Rounded rect shader. All float variables carry an explicit precision so the
// same source works for desktop GL (qualifiers are defined away by Qt) and
// GLES2 on the phone (fragment shaders have no default float precision).

const char *kRectVertex = R"(
attribute highp vec4 aPos;
attribute highp vec2 aLocal;
attribute highp vec2 aHalf;
attribute highp vec4 aParams;
attribute lowp vec4 aFill;
attribute lowp vec4 aBorder;
uniform highp mat4 qt_Matrix;
uniform lowp float qt_Opacity;
varying highp vec2 vLocal;
varying highp vec2 vHalf;
varying highp vec3 vParams;
varying lowp vec4 vFill;
varying lowp vec4 vBorder;
void main() {
    vLocal = aLocal;
    vHalf = aHalf;
    vParams = aParams.xyz;
    vFill = vec4(aFill.rgb * aFill.a, aFill.a) * qt_Opacity;
    vBorder = vec4(aBorder.rgb * aBorder.a, aBorder.a) * qt_Opacity;
    gl_Position = qt_Matrix * aPos;
}
)";

const char *kRectFragment = R"(
varying highp vec2 vLocal;
varying highp vec2 vHalf;
varying highp vec3 vParams;
varying lowp vec4 vFill;
varying lowp vec4 vBorder;
void main() {
    highp float radius = vParams.x;
    highp float soft = vParams.y;
    highp float border = vParams.z;
    highp vec2 q = abs(vLocal) - vHalf + vec2(radius);
    highp float d = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - radius;
    lowp float outer = 1.0 - smoothstep(-soft, soft, d);
    lowp vec4 color = vFill;
    if (border > 0.0) {
        lowp float inner = 1.0 - smoothstep(-soft, soft, d + border);
        color = mix(vBorder, vFill, inner);
    }
    gl_FragColor = color * outer;
}
)";

const char *kTextVertex = R"(
attribute highp vec4 aPos;
attribute highp vec2 aUv;
attribute lowp vec4 aColor;
uniform highp mat4 qt_Matrix;
uniform lowp float qt_Opacity;
varying highp vec2 vUv;
varying lowp vec4 vColor;
void main() {
    vUv = aUv;
    vColor = vec4(aColor.rgb * aColor.a, aColor.a) * qt_Opacity;
    gl_Position = qt_Matrix * aPos;
}
)";

const char *kTextFragment = R"(
uniform lowp sampler2D tex;
varying highp vec2 vUv;
varying lowp vec4 vColor;
void main() {
    gl_FragColor = vColor * texture2D(tex, vUv).a;
}
)";

class RectShader : public QSGMaterialShader
{
public:
    const char *vertexShader() const override { return kRectVertex; }
    const char *fragmentShader() const override { return kRectFragment; }
    char const *const *attributeNames() const override
    {
        static const char *names[] = {"aPos", "aLocal", "aHalf", "aParams", "aFill", "aBorder", nullptr};
        return names;
    }
    void initialize() override
    {
        m_matrix = program()->uniformLocation("qt_Matrix");
        m_opacity = program()->uniformLocation("qt_Opacity");
    }
    void updateState(const RenderState &state, QSGMaterial *, QSGMaterial *) override
    {
        if (state.isMatrixDirty())
            program()->setUniformValue(m_matrix, state.combinedMatrix());
        if (state.isOpacityDirty())
            program()->setUniformValue(m_opacity, state.opacity());
    }

private:
    int m_matrix = -1;
    int m_opacity = -1;
};

class TextShader : public QSGMaterialShader
{
public:
    const char *vertexShader() const override { return kTextVertex; }
    const char *fragmentShader() const override { return kTextFragment; }
    char const *const *attributeNames() const override
    {
        static const char *names[] = {"aPos", "aUv", "aColor", nullptr};
        return names;
    }
    void initialize() override
    {
        m_matrix = program()->uniformLocation("qt_Matrix");
        m_opacity = program()->uniformLocation("qt_Opacity");
        program()->setUniformValue("tex", 0);
    }
    void updateState(const RenderState &state, QSGMaterial *newMaterial, QSGMaterial *) override
    {
        if (state.isMatrixDirty())
            program()->setUniformValue(m_matrix, state.combinedMatrix());
        if (state.isOpacityDirty())
            program()->setUniformValue(m_opacity, state.opacity());
        auto *m = static_cast<TextMaterial *>(newMaterial);
        if (m->texture) {
            QOpenGLContext::currentContext()->functions()->glActiveTexture(GL_TEXTURE0);
            m->texture->bind();
        }
    }

private:
    int m_matrix = -1;
    int m_opacity = -1;
};

inline quint8 c8(qreal v)
{
    return quint8(qBound(0, int(v * 255.0 + 0.5), 255));
}

} // namespace

// ---------------------------------------------------------------------------

RoundedRectMaterial::RoundedRectMaterial()
{
    setFlag(Blending);
}

QSGMaterialType *RoundedRectMaterial::type() const
{
    static QSGMaterialType t;
    return &t;
}

QSGMaterialShader *RoundedRectMaterial::createShader() const
{
    return new RectShader;
}

int RoundedRectMaterial::compare(const QSGMaterial *) const
{
    return 0; // stateless: every instance can be batched together
}

const QSGGeometry::AttributeSet &RoundedRectMaterial::attributes()
{
    static const QSGGeometry::Attribute attrs[] = {
        QSGGeometry::Attribute::createWithAttributeType(0, 2, QSGGeometry::FloatType, QSGGeometry::PositionAttribute),
        QSGGeometry::Attribute::createWithAttributeType(1, 2, QSGGeometry::FloatType, QSGGeometry::UnknownAttribute),
        QSGGeometry::Attribute::createWithAttributeType(2, 2, QSGGeometry::FloatType, QSGGeometry::UnknownAttribute),
        QSGGeometry::Attribute::createWithAttributeType(3, 4, QSGGeometry::FloatType, QSGGeometry::UnknownAttribute),
        QSGGeometry::Attribute::createWithAttributeType(4, 4, QSGGeometry::UnsignedByteType, QSGGeometry::ColorAttribute),
        QSGGeometry::Attribute::createWithAttributeType(5, 4, QSGGeometry::UnsignedByteType, QSGGeometry::ColorAttribute),
    };
    static const QSGGeometry::AttributeSet set = {6, int(sizeof(RectVertex)), attrs};
    return set;
}

void RectBatch::add(const QRectF &r, qreal radius, const QColor &fill, qreal soft,
                    qreal border, const QColor &borderColor, qreal opacity)
{
    if (r.isEmpty() || (fill.alpha() == 0 && (border <= 0 || borderColor.alpha() == 0)))
        return;
    if (m_vertices.size() + 4 > 65535)
        return;
    const float hw = float(r.width() / 2), hh = float(r.height() / 2);
    const float rad = float(qMin<qreal>(radius, qMin(r.width(), r.height()) / 2));
    const float pad = float(soft) + 1.0f; // room for the anti-aliased edge
    const float cx = float(r.center().x()), cy = float(r.center().y());
    const quint16 base = quint16(m_vertices.size());
    const QColor f = fill;
    const QColor b = borderColor;
    const qreal fa = f.alphaF() * opacity, ba = b.alphaF() * opacity;
    const float sx[4] = {-1, 1, -1, 1};
    const float sy[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; ++i) {
        RectVertex v;
        v.lx = sx[i] * (hw + pad);
        v.ly = sy[i] * (hh + pad);
        v.x = cx + v.lx;
        v.y = cy + v.ly;
        v.hw = hw;
        v.hh = hh;
        v.radius = rad;
        v.soft = float(soft);
        v.border = float(border);
        v.pad = 0;
        v.r = c8(f.redF()); v.g = c8(f.greenF()); v.b = c8(f.blueF()); v.a = c8(fa);
        v.br = c8(b.redF()); v.bg = c8(b.greenF()); v.bb = c8(b.blueF()); v.ba = c8(ba);
        m_vertices.append(v);
    }
    const quint16 idx[6] = {0, 1, 2, 2, 1, 3};
    for (quint16 i : idx)
        m_indices.append(quint16(base + i));
}

void RectBatch::upload(QSGGeometry *g) const
{
    g->allocate(m_vertices.size(), m_indices.size());
    if (!m_vertices.isEmpty())
        std::memcpy(g->vertexData(), m_vertices.constData(), size_t(m_vertices.size()) * sizeof(RectVertex));
    if (!m_indices.isEmpty())
        std::memcpy(g->indexData(), m_indices.constData(), size_t(m_indices.size()) * sizeof(quint16));
}

// ---------------------------------------------------------------------------

TextMaterial::TextMaterial()
{
    setFlag(Blending);
}

QSGMaterialType *TextMaterial::type() const
{
    static QSGMaterialType t;
    return &t;
}

QSGMaterialShader *TextMaterial::createShader() const
{
    return new TextShader;
}

int TextMaterial::compare(const QSGMaterial *other) const
{
    const auto *o = static_cast<const TextMaterial *>(other);
    if (texture == o->texture)
        return 0;
    return texture < o->texture ? -1 : 1;
}

const QSGGeometry::AttributeSet &TextMaterial::attributes()
{
    static const QSGGeometry::Attribute attrs[] = {
        QSGGeometry::Attribute::createWithAttributeType(0, 2, QSGGeometry::FloatType, QSGGeometry::PositionAttribute),
        QSGGeometry::Attribute::createWithAttributeType(1, 2, QSGGeometry::FloatType, QSGGeometry::TexCoordAttribute),
        QSGGeometry::Attribute::createWithAttributeType(2, 4, QSGGeometry::UnsignedByteType, QSGGeometry::ColorAttribute),
    };
    static const QSGGeometry::AttributeSet set = {3, int(sizeof(TextVertex)), attrs};
    return set;
}

void TextBatch::add(const QRectF &r, const QRectF &uv, const QColor &color, qreal opacity)
{
    if (r.isEmpty() || color.alpha() == 0 || m_vertices.size() + 4 > 65535)
        return;
    const quint16 base = quint16(m_vertices.size());
    const quint8 cr = c8(color.redF()), cg = c8(color.greenF()), cb = c8(color.blueF());
    const quint8 ca = c8(color.alphaF() * opacity);
    const QPointF pts[4] = {r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight()};
    const QPointF uvs[4] = {uv.topLeft(), uv.topRight(), uv.bottomLeft(), uv.bottomRight()};
    for (int i = 0; i < 4; ++i)
        m_vertices.append({float(pts[i].x()), float(pts[i].y()), float(uvs[i].x()), float(uvs[i].y()), cr, cg, cb, ca});
    const quint16 idx[6] = {0, 1, 2, 2, 1, 3};
    for (quint16 i : idx)
        m_indices.append(quint16(base + i));
}

void TextBatch::upload(QSGGeometry *g) const
{
    g->allocate(m_vertices.size(), m_indices.size());
    if (!m_vertices.isEmpty())
        std::memcpy(g->vertexData(), m_vertices.constData(), size_t(m_vertices.size()) * sizeof(TextVertex));
    if (!m_indices.isEmpty())
        std::memcpy(g->indexData(), m_indices.constData(), size_t(m_indices.size()) * sizeof(quint16));
}
