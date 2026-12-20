#include "keyboarditem.h"
#include "settings.h"
#include "keyboard/keyboardcontroller.h"
#include "materials.h"

#include <QLoggingCategory>
#include "paths.h"

#include <QLocale>
#include <QQuickWindow>
#include <QSet>
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <QSGOpacityNode>
#include <QSGSimpleRectNode>
#include <QSGSimpleTextureNode>
#include <QSGTransformNode>
#include <QSGVertexColorMaterial>
#include <QtMath>

namespace {

constexpr qint64 kTrailFadeMs = 260;
constexpr qint64 kBalloonInMs = 60;
constexpr qint64 kBalloonOutMs = 90;
constexpr qint64 kPopupInMs = 90;
// Touch diagnostics: QT_LOGGING_RULES="yumiboard.input.debug=true".
Q_LOGGING_CATEGORY(lcInput, "yumiboard.input", QtInfoMsg)

constexpr int kRepeatDelayMs = 380;
constexpr int kRepeatIntervalMs = 55;
// Holding backspace this long (from the press) switches to deleting whole
// words, one every kWordRepeatTicks repeat ticks (setting typing/backspaceWords).
constexpr qint64 kWordDeleteAfterMs = 800;
constexpr int kWordRepeatTicks = 4;
constexpr qint64 kHideReturnMs = 160;

qreal easeOut(qreal t)
{
    t = qBound<qreal>(0, t, 1);
    return 1 - (1 - t) * (1 - t) * (1 - t);
}

// The scene graph for the keyboard. Owns the textures (deleted on the render
// thread together with the node).
class KeyboardNode : public QSGTransformNode
{
public:
    KeyboardNode()
    {
        background = new QSGSimpleRectNode;
        appendChildNode(background);

        bgOpacity = new QSGOpacityNode;
        appendChildNode(bgOpacity);

        rects = makeRectNode();
        texts = makeTextNode();
        sugTexts = makeTextNode();
        appendChildNode(rects);
        appendChildNode(texts);
        appendChildNode(sugTexts);

        trail = new QSGGeometryNode;
        auto *tg = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 0);
        tg->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        trail->setGeometry(tg);
        trail->setMaterial(new QSGVertexColorMaterial);
        trail->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
        appendChildNode(trail);

        overlayRects = makeRectNode();
        overlayTexts = makeTextNode();
        appendChildNode(overlayRects);
        appendChildNode(overlayTexts);
    }

    ~KeyboardNode() override
    {
        delete atlasTexture;
        delete sugTexture;
        delete bgTexture;
    }

    static QSGGeometryNode *makeRectNode()
    {
        auto *n = new QSGGeometryNode;
        auto *g = new QSGGeometry(RoundedRectMaterial::attributes(), 0, 0, QSGGeometry::UnsignedShortType);
        g->setDrawingMode(QSGGeometry::DrawTriangles);
        n->setGeometry(g);
        n->setMaterial(new RoundedRectMaterial);
        n->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
        return n;
    }

    static QSGGeometryNode *makeTextNode()
    {
        auto *n = new QSGGeometryNode;
        auto *g = new QSGGeometry(TextMaterial::attributes(), 0, 0, QSGGeometry::UnsignedShortType);
        g->setDrawingMode(QSGGeometry::DrawTriangles);
        n->setGeometry(g);
        n->setMaterial(new TextMaterial);
        n->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
        return n;
    }

    QSGSimpleRectNode *background = nullptr;
    QSGOpacityNode *bgOpacity = nullptr;
    QSGSimpleTextureNode *bgImage = nullptr;
    QSGGeometryNode *rects = nullptr;
    QSGGeometryNode *texts = nullptr;
    QSGGeometryNode *sugTexts = nullptr;
    QSGGeometryNode *trail = nullptr;
    QSGGeometryNode *overlayRects = nullptr;
    QSGGeometryNode *overlayTexts = nullptr;

    QSGTexture *atlasTexture = nullptr;
    int atlasVersion = -1;
    QSGTexture *sugTexture = nullptr;
    int sugVersion = -1;
    QSGTexture *bgTexture = nullptr;
    int bgVersion = -1;
};

} // namespace

KeyboardItem::KeyboardItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setAcceptTouchEvents(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    m_clock.start();

    m_longPressTimer.setSingleShot(true);
    connect(&m_longPressTimer, &QTimer::timeout, this, &KeyboardItem::onLongPress);
    m_repeatTimer.setInterval(kRepeatIntervalMs);
    connect(&m_repeatTimer, &QTimer::timeout, this, &KeyboardItem::onRepeat);
}

KeyboardItem::~KeyboardItem() = default;

void KeyboardItem::setController(KeyboardController *c)
{
    if (c == m_controller)
        return;
    if (m_controller)
        disconnect(m_controller, nullptr, this, nullptr);
    m_controller = c;
    if (c) {
        connect(c, &KeyboardController::layerChanged, this, &KeyboardItem::onLayerChanged);
        connect(c, &KeyboardController::shiftChanged, this, [this] { update(); });
        // Bottom padding or orientation can move the keys without resizing us.
        connect(c, &KeyboardController::sizeChanged, this, [this] {
            if (m_controller && m_controller->keyArea() != keyAreaRect())
                relayout();
            update();
        });
        connect(c, &KeyboardController::themeChanged, this, &KeyboardItem::onThemeChanged);
        connect(c, &KeyboardController::suggestionsChanged, this, &KeyboardItem::onSuggestionsChanged);
        connect(c, &KeyboardController::resizeModeChanged, this, [this] {
            m_atlasDirty = true;
            polish();
            update();
        });
        if (!m_themeValues.isEmpty())
            setThemeValues(m_themeValues);
    }
    relayout();
    onThemeChanged();
    Q_EMIT controllerChanged();
}

void KeyboardItem::setDemo(bool on)
{
    if (on == m_demo)
        return;
    m_demo = on;
    if (on && isComponentComplete())
        createDemoController();
    Q_EMIT demoChanged();
}

QObject *KeyboardItem::settings() const
{
    return m_demoSettings.data();
}

void KeyboardItem::setSettings(QObject *s)
{
    Settings *settings = qobject_cast<Settings *>(s);
    if (settings == m_demoSettings)
        return;
    m_demoSettings = settings;
    if (m_demo && isComponentComplete())
        createDemoController();
    Q_EMIT settingsChanged();
}

void KeyboardItem::componentComplete()
{
    QQuickItem::componentComplete();
    // Created here, once demo and settings are both known (QML sets
    // properties in no particular order).
    if (m_demo && !m_ownController)
        createDemoController();
}

void KeyboardItem::setLandscape(bool on)
{
    if (on == m_landscape)
        return;
    m_landscape = on;
    if (m_ownController)
        m_ownController->setLandscape(on);
    Q_EMIT landscapeChanged();
}

qreal KeyboardItem::dpScale() const
{
    return Paths::dp(1);
}

void KeyboardItem::createDemoController()
{
    KeyboardController *old = m_ownController;
    m_ownController = new KeyboardController(m_demoSettings, nullptr, this, false);
    m_ownController->setPreview(true);
    m_ownController->setLandscape(m_landscape);
    setController(m_ownController);
    delete old;
}

void KeyboardItem::setThemeValues(const QVariantMap &v)
{
    m_themeValues = v;
    if (m_controller) {
        if (v.isEmpty()) {
            m_controller->clearThemeOverride();
        } else {
            Theme t;
            t.id = QStringLiteral("preview");
            t.dark = m_themeDark;
            for (auto it = v.cbegin(); it != v.cend(); ++it)
                t.setValue(it.key(), it.value());
            m_controller->setThemeOverride(t);
        }
    }
    Q_EMIT themeValuesChanged();
}

void KeyboardItem::setThemeDark(bool d)
{
    if (d == m_themeDark)
        return;
    m_themeDark = d;
    if (!m_themeValues.isEmpty())
        setThemeValues(m_themeValues); // re-apply with the new flag
    else
        Q_EMIT themeValuesChanged();
}

// ---------------------------------------------------------------------------
// geometry

QRectF KeyboardItem::suggestionBarRect() const
{
    if (!m_controller || !m_controller->suggestionBarVisible())
        return QRectF();
    // Sized from the keyboard without its corner padding, so the padding
    // never changes the bar.
    const qreal pad = m_controller->isFloatingPad() ? 0 : m_controller->bottomPadding();
    return QRectF(0, 0, width(), KeyboardController::suggestionBarHeight(qMax<qreal>(0, height() - pad)));
}

QRectF KeyboardItem::keyAreaRect() const
{
    const qreal top = suggestionBarRect().height();
    const qreal padX = Paths::dp(3), padTop = Paths::dp(2);
    // Extra room under the bottom row for rounded screen corners.
    const qreal padBottom = Paths::dp(4) + (m_controller ? m_controller->bottomPadding() : 0);
    QRectF r(padX, top + padTop, qMax<qreal>(0, width() - 2 * padX),
             qMax<qreal>(0, height() - top - padTop - padBottom));
    // A floating number pad: keys inset from the rounded card's edge.
    if (m_controller && m_controller->isFloatingPad()) {
        const qreal in = KeyboardController::floatingInset();
        return QRectF(in, top + in, qMax<qreal>(0, width() - 2 * in), qMax<qreal>(0, height() - top - 2 * in));
    }
    // A number pad's few columns would stretch across a landscape screen.
    if (m_controller && m_controller->isCompactPad() && r.width() > r.height() * 2.0) {
        const qreal w = r.height() * 2.0;
        r = QRectF(r.center().x() - w / 2.0, r.top(), w, r.height());
    }
    return r;
}

void KeyboardItem::relayout()
{
    if (!m_controller || width() <= 0 || height() <= 0)
        return;
    m_controller->setKeyArea(keyAreaRect());
    m_atlasDirty = true;
    m_sugAtlasDirty = true;
    polish();
    update();
}

void KeyboardItem::geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChanged(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        cancelAll();
        relayout();
    }
}

void KeyboardItem::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);
    if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange) {
        m_atlasDirty = true;
        m_sugAtlasDirty = true;
        polish();
    }
}

void KeyboardItem::onLayerChanged()
{
    // Suggestion bar visibility depends on the editor state: re-place keys if needed.
    if (m_controller && m_controller->keyArea() != keyAreaRect()) {
        m_controller->setKeyArea(keyAreaRect());
        return; // setKeyArea emits layerChanged again
    }
    cancelAll();
    m_atlasDirty = true;
    polish();
    update();
}

void KeyboardItem::onThemeChanged()
{
    m_atlasDirty = true;
    m_sugAtlasDirty = true;
    const QString img = m_controller ? m_controller->theme().string(QStringLiteral("background.image")) : QString();
    if (img != m_bgPath) {
        m_bgPath = img;
        m_bgImage = img.isEmpty() ? QImage() : QImage(img.startsWith(QLatin1String("file://")) ? img.mid(7) : img);
        ++m_bgVersion;
    }
    polish();
    update();
}

void KeyboardItem::onSuggestionsChanged()
{
    m_sugAtlasDirty = true;
    polish();
    update();
}

void KeyboardItem::scheduleFrame()
{
    if (m_frameQueued)
        return;
    m_frameQueued = true;
    QMetaObject::invokeMethod(this, [this] {
        m_frameQueued = false;
        update();
    }, Qt::QueuedConnection);
}

// ---------------------------------------------------------------------------
// fonts / atlas

void KeyboardItem::computeFonts()
{
    const Theme &th = m_controller->theme();
    const Layer &layer = m_controller->layer();
    const qreal rowH = layer.rows.isEmpty() ? Paths::dp(48) : keyAreaRect().height() / layer.rows.size();
    const qreal scale = th.number(QStringLiteral("font.scale"));
    const int labelPx = int(qBound(Paths::dp(11), rowH * scale, Paths::dp(34)));
    QFont base(th.string(QStringLiteral("font.family")));
    base.setBold(th.flag(QStringLiteral("font.bold")));
    base.setStyleStrategy(QFont::PreferAntialias);

    m_fonts.label = base;
    m_fonts.label.setPixelSize(labelPx);
    m_fonts.small = base;
    m_fonts.small.setPixelSize(qMax(9, int(labelPx * 0.62)));
    m_fonts.hint = base;
    m_fonts.hint.setBold(false);
    m_fonts.hint.setPixelSize(qMax(8, int(labelPx * 0.5)));
    m_fonts.preview = base;
    m_fonts.preview.setPixelSize(int(labelPx * 1.55));
    m_fonts.popup = base;
    m_fonts.popup.setPixelSize(int(labelPx * 1.05));
    const qreal barH = suggestionBarRect().height();
    m_fonts.suggestion = base;
    m_fonts.suggestion.setBold(false);
    m_fonts.suggestion.setPixelSize(qMax(10, int((barH > 0 ? barH : Paths::dp(40)) * 0.42)));
    m_fonts.suggestionBold = m_fonts.suggestion;
    m_fonts.suggestionBold.setBold(true);
    m_fonts.icon = labelPx * 1.15;
}

bool KeyboardItem::hasIcon(const Key &k) const
{
    switch (k.action) {
    case KeyAction::Shift:
    case KeyAction::Backspace:
    case KeyAction::Enter:
    case KeyAction::Tab:
    case KeyAction::Globe:
        return true;
    default:
        return false;
    }
}

Icon KeyboardItem::iconFor(const Key &k) const
{
    switch (k.action) {
    case KeyAction::Shift:
        if (m_controller->shift() == KeyboardController::Shift::Locked)
            return Icon::CapsLock;
        return m_controller->shift() == KeyboardController::Shift::Once ? Icon::ShiftOn : Icon::Shift;
    case KeyAction::Backspace: return Icon::Backspace;
    case KeyAction::Enter: return Icon::Enter;
    case KeyAction::Tab: return Icon::Tab;
    default: return Icon::Globe;
    }
}

static Icon popupIcon(const QString &item)
{
    if (item == PopupAction::Settings) return Icon::Settings;
    if (item == PopupAction::Resize) return Icon::Resize;
    return Icon::Hide;
}

QString KeyboardItem::labelKey(const Key &k, bool shifted) const
{
    if (k.action == KeyAction::Space)
        return GlyphAtlas::textKey(m_controller->spaceLabel(), m_fonts.small);
    QString label = k.displayLabel(shifted);
    if (k.action == KeyAction::Char && shifted && k.label.isEmpty())
        label = k.shiftedText(m_controller->locale());
    const bool smallLabel = label.size() > 2 || k.action != KeyAction::Char;
    return GlyphAtlas::textKey(label, smallLabel ? m_fonts.small : m_fonts.label);
}

void KeyboardItem::updatePolish()
{
    if (!m_controller)
        return;
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    if (m_atlasDirty) {
        m_atlasDirty = false;
        computeFonts();
        m_atlas.begin(dpr);
        const QString locale = m_controller->locale();
        for (const auto &row : m_controller->layer().rows) {
            for (const Key &k : row) {
                if (hasIcon(k)) {
                    if (k.action == KeyAction::Shift) {
                        m_atlas.addIcon(Icon::Shift, m_fonts.icon);
                        m_atlas.addIcon(Icon::ShiftOn, m_fonts.icon);
                        m_atlas.addIcon(Icon::CapsLock, m_fonts.icon);
                    } else {
                        m_atlas.addIcon(iconFor(k), m_fonts.icon);
                    }
                    continue;
                }
                if (k.action == KeyAction::Space) {
                    if (!m_controller->spaceLabel().isEmpty())
                        m_atlas.addText(m_controller->spaceLabel(), m_fonts.small);
                    continue;
                }
                for (int s = 0; s < 2; ++s) {
                    QString label = k.displayLabel(s);
                    if (k.action == KeyAction::Char && s && k.label.isEmpty())
                        label = k.shiftedText(locale);
                    const bool smallLabel = label.size() > 2 || k.action != KeyAction::Char;
                    m_atlas.addText(label, smallLabel ? m_fonts.small : m_fonts.label);
                    if (k.action == KeyAction::Char)
                        m_atlas.addText(label, m_fonts.preview);
                }
                if (!k.hint.isEmpty())
                    m_atlas.addText(k.hint, m_fonts.hint);
                for (const QString &p : k.popup) {
                    if (PopupAction::isAction(p)) {
                        m_atlas.addIcon(popupIcon(p), m_fonts.icon);
                        continue;
                    }
                    m_atlas.addText(p, m_fonts.popup);
                    m_atlas.addText(QLocale(locale).toUpper(p), m_fonts.popup);
                }
            }
        }
        m_atlas.addIcon(Icon::Resize, m_fonts.icon * 1.4);
        m_atlas.addIcon(Icon::Check, m_fonts.icon * 1.2);
        m_atlas.finish();
    }
    if (m_sugAtlasDirty) {
        m_sugAtlasDirty = false;
        if (m_fonts.suggestion.pixelSize() <= 0)
            computeFonts();
        m_sugAtlas.begin(dpr);
        for (const SuggestionItem &s : m_controller->suggestions())
            m_sugAtlas.addText(s.text, s.highlight ? m_fonts.suggestionBold : m_fonts.suggestion);
        m_sugAtlas.finish();
    }
}

// ---------------------------------------------------------------------------
// rendering

QSGNode *KeyboardItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    if (!m_controller || width() <= 0 || height() <= 0) {
        delete oldNode;
        return nullptr;
    }
    auto *node = static_cast<KeyboardNode *>(oldNode);
    if (!node)
        node = new KeyboardNode;

    const qint64 t = now();
    bool animating = false;

    // ---- swipe-down-to-hide offset ---------------------------------------
    qreal offset = m_hideOffset;
    if (m_hideReturnT0 >= 0) {
        const qreal f = qreal(t - m_hideReturnT0) / kHideReturnMs;
        if (f >= 1) {
            m_hideReturnT0 = -1;
            offset = 0;
        } else {
            offset = m_hideReturnFrom * (1 - easeOut(f));
            animating = true;
        }
    }
    QMatrix4x4 m;
    m.translate(0, float(offset));
    if (node->matrix() != m)
        node->setMatrix(m);
    const Theme &th = m_controller->theme();
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const qreal aa = qMax<qreal>(0.35, 0.9 / dpr);

    // ---- textures ---------------------------------------------------------
    if (node->atlasVersion != m_atlas.version() && !m_atlas.image().isNull()) {
        delete node->atlasTexture;
        node->atlasTexture = window()->createTextureFromImage(m_atlas.image());
        node->atlasTexture->setFiltering(QSGTexture::Linear);
        node->atlasVersion = m_atlas.version();
        static_cast<TextMaterial *>(node->texts->material())->texture = node->atlasTexture;
        static_cast<TextMaterial *>(node->overlayTexts->material())->texture = node->atlasTexture;
        node->texts->markDirty(QSGNode::DirtyMaterial);
        node->overlayTexts->markDirty(QSGNode::DirtyMaterial);
    }
    if (node->sugVersion != m_sugAtlas.version() && !m_sugAtlas.image().isNull()) {
        delete node->sugTexture;
        node->sugTexture = window()->createTextureFromImage(m_sugAtlas.image());
        node->sugTexture->setFiltering(QSGTexture::Linear);
        node->sugVersion = m_sugAtlas.version();
        static_cast<TextMaterial *>(node->sugTexts->material())->texture = node->sugTexture;
        node->sugTexts->markDirty(QSGNode::DirtyMaterial);
    }

    // ---- background -------------------------------------------------------
    // A floating number pad is a rounded card (drawn with the keys below);
    // the plain full-size background stays transparent.
    const bool floating = m_controller->isFloatingPad();
    node->background->setRect(boundingRect());
    node->background->setColor(floating ? QColor(Qt::transparent) : th.color(QStringLiteral("background.color")));
    if (node->bgVersion != m_bgVersion) {
        node->bgVersion = m_bgVersion;
        if (node->bgImage) {
            node->bgOpacity->removeChildNode(node->bgImage);
            delete node->bgImage;
            node->bgImage = nullptr;
        }
        delete node->bgTexture;
        node->bgTexture = nullptr;
        if (!m_bgImage.isNull()) {
            node->bgTexture = window()->createTextureFromImage(m_bgImage);
            node->bgImage = new QSGSimpleTextureNode;
            node->bgImage->setTexture(node->bgTexture);
            node->bgOpacity->appendChildNode(node->bgImage);
        }
    }
    if (node->bgImage) {
        // Cover-fit the image.
        const QSizeF is = m_bgImage.size();
        const qreal s = qMax(width() / is.width(), height() / is.height());
        const QSizeF sz = is * s;
        node->bgImage->setRect(QRectF((width() - sz.width()) / 2, (height() - sz.height()) / 2, sz.width(), sz.height()));
        node->bgOpacity->setOpacity(floating ? 0.0 : th.number(QStringLiteral("background.imageOpacity")));
    }

    // ---- keys ---------------------------------------------------------------
    RectBatch rects;
    TextBatch texts;
    TextBatch sugTexts;
    if (floating) {
        rects.add(boundingRect(), KeyboardController::floatingRadius(), th.color(QStringLiteral("background.color")), aa,
                  qMax<qreal>(1.0, Paths::dp(1)), th.color(QStringLiteral("suggestions.divider")));
    }
    RectBatch overlay;
    TextBatch overlayTexts;

    const qreal gapH = Paths::dp(th.number(QStringLiteral("key.gapH"))) / 2;
    const qreal gapV = Paths::dp(th.number(QStringLiteral("key.gapV"))) / 2;
    const qreal radius = Paths::dp(th.number(QStringLiteral("key.radius")));
    const qreal border = Paths::dp(th.number(QStringLiteral("key.borderWidth")));
    const QColor borderColor = th.color(QStringLiteral("key.border"));
    const qreal shadow = Paths::dp(th.number(QStringLiteral("key.shadowSize")));
    const QColor shadowColor = th.color(QStringLiteral("key.shadow"));
    const bool shifted = m_controller->shifted();

    // Which keys are currently held.
    QSet<int> pressed;
    int bsWords = 0;
    for (const Pointer &p : qAsConst(m_pointers)) {
        if (p.mode == Mode::Tap || p.mode == Mode::Popup || p.mode == Mode::SpaceDrag || p.mode == Mode::BackspaceDrag)
            pressed.insert(p.row * 1000 + p.col);
        if (p.mode == Mode::BackspaceDrag)
            bsWords = p.words;
    }
    Q_UNUSED(bsWords)

    const Layer &layer = m_controller->layer();
    for (int r = 0; r < layer.rows.size(); ++r) {
        for (int c = 0; c < layer.rows[r].size(); ++c) {
            const Key &k = layer.rows[r][c];
            const QRectF kr = k.rect.adjusted(gapH, gapV, -gapH, -gapV);
            const bool down = pressed.contains(r * 1000 + c);
            QString group = QStringLiteral("key");
            if (k.style == KeyStyle::Special)
                group = QStringLiteral("special");
            else if (k.style == KeyStyle::Accent)
                group = QStringLiteral("accent");
            const QColor fill = th.color(group + (down ? QStringLiteral(".pressed") : QStringLiteral(".color")));
            const QColor fg = th.color(group == QLatin1String("key") ? QStringLiteral("key.text") : group + QStringLiteral(".text"));
            if (shadow > 0 && shadowColor.alpha() > 0)
                rects.add(kr.translated(0, shadow * 0.6), radius, shadowColor, shadow);
            rects.add(kr, radius, fill, aa, border, borderColor);

            if (hasIcon(k)) {
                const QColor ic = (k.action == KeyAction::Shift && m_controller->shift() != KeyboardController::Shift::Off)
                                      ? th.color(QStringLiteral("accent.color"))
                                      : fg;
                if (const auto *e = m_atlas.find(GlyphAtlas::iconKey(iconFor(k), m_fonts.icon))) {
                    QRectF ir(QPointF(), e->size);
                    ir.moveCenter(kr.center());
                    texts.add(ir, e->uv, k.action == KeyAction::Shift ? ic : fg);
                }
                continue;
            }
            if (const auto *e = m_atlas.find(labelKey(k, shifted && k.action == KeyAction::Char))) {
                QRectF lr(QPointF(), e->size);
                lr.moveCenter(kr.center());
                texts.add(lr, e->uv, k.action == KeyAction::Space ? th.color(QStringLiteral("key.hint")) : fg);
            }
            if (!k.hint.isEmpty()) {
                if (const auto *e = m_atlas.find(GlyphAtlas::textKey(k.hint, m_fonts.hint))) {
                    QRectF hr(QPointF(), e->size);
                    hr.moveTopRight(kr.topRight() + QPointF(-Paths::dp(2), Paths::dp(1)));
                    texts.add(hr, e->uv, th.color(QStringLiteral("key.hint")));
                }
            }
        }
    }

    // ---- suggestion bar -----------------------------------------------------
    const QRectF bar = suggestionBarRect();
    if (!bar.isEmpty()) {
        rects.add(bar, 0, th.color(QStringLiteral("suggestions.background")), 0.01);
        const auto &sugs = m_controller->suggestions();
        const int n = sugs.size();
        if (n > 0) {
            const qreal cw = bar.width() / n;
            for (int i = 0; i < n; ++i) {
                const QRectF cell(bar.left() + i * cw, bar.top(), cw, bar.height());
                if (i > 0) {
                    rects.add(QRectF(cell.left() - 0.5, cell.top() + bar.height() * 0.25, 1, bar.height() * 0.5), 0,
                              th.color(QStringLiteral("suggestions.divider")), aa);
                }
                bool down = false;
                for (const Pointer &p : qAsConst(m_pointers))
                    down |= p.mode == Mode::Suggestion && p.suggestion == i;
                if (down)
                    rects.add(cell.adjusted(2, 2, -2, -2), Paths::dp(4), th.color(QStringLiteral("key.pressed")), aa);
                const SuggestionItem &s = sugs[i];
                const auto *e = m_sugAtlas.find(GlyphAtlas::textKey(s.text, s.highlight ? m_fonts.suggestionBold : m_fonts.suggestion));
                if (e) {
                    QSizeF sz = e->size;
                    QRectF uv = e->uv;
                    if (sz.width() > cw - Paths::dp(8)) {
                        // Too long: clip the label (cheap, no re-layout).
                        const qreal f = (cw - Paths::dp(8)) / sz.width();
                        uv.setWidth(uv.width() * f);
                        sz.setWidth(sz.width() * f);
                    }
                    QRectF lr(QPointF(), sz);
                    lr.moveCenter(cell.center());
                    sugTexts.add(lr, uv, th.color(s.highlight ? QStringLiteral("suggestions.highlight") : QStringLiteral("suggestions.text")));
                }
            }
        }
    }

    // ---- resize overlay -------------------------------------------------------
    if (m_controller->resizeMode()) {
        const QColor accent = th.color(QStringLiteral("accent.color"));
        QColor veil = th.color(QStringLiteral("background.color"));
        veil.setAlphaF(0.72);
        overlay.add(boundingRect(), 0, veil, 0.01);
        const qreal hb = Paths::dp(6);
        overlay.add(QRectF(width() * 0.3, Paths::dp(4), width() * 0.4, hb), hb / 2, accent, aa);
        overlay.add(QRectF(Paths::dp(4), height() * 0.3, hb, height() * 0.4), hb / 2, accent, aa);
        overlay.add(QRectF(width() - Paths::dp(4) - hb, height() * 0.3, hb, height() * 0.4), hb / 2, accent, aa);
        const QRectF done = resizeDoneRect();
        overlay.add(done, done.width() / 2, accent, aa);
        if (const auto *e = m_atlas.find(GlyphAtlas::iconKey(Icon::Check, m_fonts.icon * 1.2))) {
            QRectF ir(QPointF(), e->size);
            ir.moveCenter(done.center());
            overlayTexts.add(ir, e->uv, th.color(QStringLiteral("accent.text")));
        }
        if (const auto *e = m_atlas.find(GlyphAtlas::iconKey(Icon::Resize, m_fonts.icon * 1.4))) {
            QRectF ir(QPointF(), e->size);
            ir.moveCenter(QPointF(width() / 2, done.top() - e->size.height()));
            overlayTexts.add(ir, e->uv, accent);
        }
    }

    // ---- key preview balloon --------------------------------------------------
    if (m_balloon.visible || m_balloon.tHide >= 0) {
        qreal opacity = 1, scale = easeOut(qreal(t - m_balloon.t0) / kBalloonInMs);
        if (m_balloon.tHide >= 0) {
            opacity = 1 - qreal(t - m_balloon.tHide) / kBalloonOutMs;
            if (opacity <= 0) {
                m_balloon.tHide = -1;
                opacity = 0;
            }
        }
        if (opacity > 0) {
            const QRectF k = m_balloon.keyRect.adjusted(gapH, gapV, -gapH, -gapV);
            const qreal w = qMax(k.width() * 1.35, m_fonts.preview.pixelSize() * 1.6);
            const qreal h = k.height() * 1.25;
            const QPointF anchor(k.center().x(), k.top() - Paths::dp(4));
            QRectF br(anchor.x() - w / 2, anchor.y() - h, w, h);
            br.moveLeft(qBound<qreal>(0, br.left(), width() - br.width()));
            const qreal sc = 0.6 + 0.4 * scale;
            QRectF sr(0, 0, br.width() * sc, br.height() * sc);
            sr.moveCenter(QPointF(br.center().x(), br.bottom() - sr.height() / 2));
            overlay.add(sr.translated(0, Paths::dp(1.5)), radius * 1.5, QColor(0, 0, 0, 70), Paths::dp(3), 0, Qt::transparent, opacity);
            overlay.add(sr, radius * 1.5, th.color(QStringLiteral("popup.color")), aa, 0, Qt::transparent, opacity);
            if (const auto *e = m_atlas.find(GlyphAtlas::textKey(m_balloon.text, m_fonts.preview))) {
                QRectF lr(QPointF(), e->size * sc);
                lr.moveCenter(sr.center());
                overlayTexts.add(lr, e->uv, th.color(QStringLiteral("popup.text")), opacity);
            }
            if (scale < 1 || m_balloon.tHide >= 0)
                animating = true;
        }
    }

    // ---- long-press popup -----------------------------------------------------
    if (m_popup.open) {
        const qreal scale = easeOut(qreal(t - m_popup.t0) / kPopupInMs);
        if (scale < 1)
            animating = true;
        const qreal opacity = 0.5 + 0.5 * scale;
        const QRectF pr = m_popup.rect;
        overlay.add(pr.translated(0, Paths::dp(2)), radius * 1.5, QColor(0, 0, 0, 80), Paths::dp(5), 0, Qt::transparent, opacity);
        overlay.add(pr, radius * 1.5, th.color(QStringLiteral("popup.color")), aa, 0, Qt::transparent, opacity);
        for (int i = 0; i < m_popup.items.size(); ++i) {
            const QRectF cell = m_popup.cells[i];
            const bool sel = i == m_popup.selected;
            if (sel)
                overlay.add(cell.adjusted(2, 2, -2, -2), radius, th.color(QStringLiteral("popup.selected")), aa, 0, Qt::transparent, opacity);
            const QString &item = m_popup.items[i];
            const QColor col = th.color(sel ? QStringLiteral("popup.selectedText") : QStringLiteral("popup.text"));
            const GlyphAtlas::Entry *e = nullptr;
            if (PopupAction::isAction(item)) {
                e = m_atlas.find(GlyphAtlas::iconKey(popupIcon(item), m_fonts.icon));
            } else {
                const QString shown = shifted ? QLocale(m_controller->locale()).toUpper(item) : item;
                e = m_atlas.find(GlyphAtlas::textKey(shown, m_fonts.popup));
            }
            if (e) {
                QRectF lr(QPointF(), e->size * (0.85 + 0.15 * scale));
                lr.moveCenter(cell.center());
                overlayTexts.add(lr, e->uv, col, opacity);
            }
        }
    }

    rects.upload(node->rects->geometry());
    node->rects->markDirty(QSGNode::DirtyGeometry);
    texts.upload(node->texts->geometry());
    node->texts->markDirty(QSGNode::DirtyGeometry);
    sugTexts.upload(node->sugTexts->geometry());
    node->sugTexts->markDirty(QSGNode::DirtyGeometry);
    overlay.upload(node->overlayRects->geometry());
    node->overlayRects->markDirty(QSGNode::DirtyGeometry);
    overlayTexts.upload(node->overlayTexts->geometry());
    node->overlayTexts->markDirty(QSGNode::DirtyGeometry);

    // ---- swipe trail ----------------------------------------------------------
    while (!m_trail.isEmpty() && t - m_trail.first().t > kTrailFadeMs)
        m_trail.removeFirst();
    QSGGeometry *tg = node->trail->geometry();
    if (m_trail.size() >= 2 && m_controller->swipeTrailEnabled()) {
        const QColor tc = th.color(QStringLiteral("trail.color"));
        const qreal tw = Paths::dp(th.number(QStringLiteral("trail.width")));
        tg->allocate(m_trail.size() * 2);
        auto *v = tg->vertexDataAsColoredPoint2D();
        for (int i = 0; i < m_trail.size(); ++i) {
            const QPointF p = m_trail[i].p;
            const QPointF a = m_trail[qMax(0, i - 1)].p, b = m_trail[qMin(m_trail.size() - 1, i + 1)].p;
            QPointF d = b - a;
            const qreal len = std::hypot(d.x(), d.y());
            QPointF nrm = len > 0.001 ? QPointF(-d.y() / len, d.x() / len) : QPointF(0, 0);
            const qreal life = 1.0 - qreal(t - m_trail[i].t) / kTrailFadeMs;
            const qreal w = tw * (0.25 + 0.75 * life) / 2;
            const qreal alpha = tc.alphaF() * qBound<qreal>(0, life, 1);
            const uchar r = uchar(tc.red() * alpha), g = uchar(tc.green() * alpha), bl = uchar(tc.blue() * alpha);
            const uchar al = uchar(255 * alpha);
            v[2 * i].set(float(p.x() + nrm.x() * w), float(p.y() + nrm.y() * w), r, g, bl, al);
            v[2 * i + 1].set(float(p.x() - nrm.x() * w), float(p.y() - nrm.y() * w), r, g, bl, al);
        }
        animating = true;
    } else {
        tg->allocate(0);
    }
    node->trail->markDirty(QSGNode::DirtyGeometry);

    if (animating)
        scheduleFrame();
    return node;
}

// ---------------------------------------------------------------------------
// input plumbing

void KeyboardItem::touchEvent(QTouchEvent *event)
{
    if (event->type() == QEvent::TouchCancel) {
        cancelAll();
        event->accept();
        return;
    }
    for (const QTouchEvent::TouchPoint &tp : event->touchPoints()) {
        switch (tp.state()) {
        case Qt::TouchPointPressed:
            pointerDown(tp.id(), tp.pos(), tp.screenPos());
            break;
        case Qt::TouchPointMoved:
            pointerMove(tp.id(), tp.pos(), tp.screenPos());
            break;
        case Qt::TouchPointReleased:
            pointerUp(tp.id(), tp.pos());
            break;
        default:
            break;
        }
    }
    event->accept();
}

void KeyboardItem::touchUngrabEvent()
{
    cancelAll();
}

void KeyboardItem::mousePressEvent(QMouseEvent *event)
{
    pointerDown(-1, event->localPos(), event->screenPos());
    event->accept();
}

void KeyboardItem::mouseMoveEvent(QMouseEvent *event)
{
    pointerMove(-1, event->localPos(), event->screenPos());
}

void KeyboardItem::mouseReleaseEvent(QMouseEvent *event)
{
    pointerUp(-1, event->localPos());
}

void KeyboardItem::mouseUngrabEvent()
{
    cancelAll();
}

KeyboardItem::Pointer *KeyboardItem::pointer(int id)
{
    for (Pointer &p : m_pointers) {
        if (p.id == id)
            return &p;
    }
    return nullptr;
}

void KeyboardItem::removePointer(int id)
{
    for (int i = 0; i < m_pointers.size(); ++i) {
        if (m_pointers[i].id == id) {
            m_pointers.remove(i);
            return;
        }
    }
}

const Key *KeyboardItem::keyFor(const Pointer &p) const
{
    return m_controller ? m_controller->layer().keyAt(p.row, p.col) : nullptr;
}

void KeyboardItem::cancelAll()
{
    m_pointers.clear();
    m_longPressTimer.stop();
    m_repeatTimer.stop();
    m_popup.open = false;
    m_hideOffset = 0;
    m_hideReturnT0 = -1;
    if (m_balloon.visible)
        hideBalloon();
    m_trailLive = false;
    update();
}

int KeyboardItem::suggestionAt(const QPointF &pos) const
{
    const QRectF bar = suggestionBarRect();
    const int n = m_controller ? m_controller->suggestions().size() : 0;
    if (bar.isEmpty() || n == 0 || !bar.contains(pos))
        return -1;
    return qBound(0, int((pos.x() - bar.left()) / (bar.width() / n)), n - 1);
}

QRectF KeyboardItem::resizeDoneRect() const
{
    const qreal d = Paths::dp(52);
    return QRectF(width() / 2 - d / 2, height() / 2 - d / 2 + Paths::dp(10), d, d);
}

KeyboardItem::ResizeZone KeyboardItem::resizeZoneAt(const QPointF &pos) const
{
    if (resizeDoneRect().adjusted(-8, -8, 8, 8).contains(pos))
        return ResizeZone::Done;
    if (pos.x() < width() * 0.18)
        return ResizeZone::Left;
    if (pos.x() > width() * 0.82)
        return ResizeZone::Right;
    return ResizeZone::Height;
}

void KeyboardItem::pointerDown(int id, const QPointF &pos, const QPointF &screenPos)
{
    if (!m_controller)
        return;
    removePointer(id);
    Pointer p;
    p.id = id;
    p.start = p.pos = pos;
    p.screenLast = screenPos;
    p.t0 = now();

    if (m_controller->resizeMode()) {
        p.mode = Mode::Resize;
        p.zone = resizeZoneAt(pos);
        m_pointers.append(p);
        return;
    }

    const int sug = suggestionAt(pos);
    // Anywhere on the bar belongs to the bar (also when it is empty), so a
    // swipe down from there never presses the key below.
    if (sug >= 0 || suggestionBarRect().contains(pos)) {
        p.mode = Mode::Suggestion;
        p.suggestion = sug;
        m_pointers.append(p);
        update();
        return;
    }

    const bool hit = m_controller->layer().hit(pos, &p.row, &p.col);
    if (lcInput().isDebugEnabled()) {
        // Geometry only: never which key was hit or where (that would put
        // what the user types, PINs included, into the system log).
        const Key *hk = hit ? m_controller->layer().keyAt(p.row, p.col) : nullptr;
        const QPointF inKey = hk && !hk->rect.isEmpty()
            ? QPointF((pos.x() - hk->rect.x()) / hk->rect.width(), (pos.y() - hk->rect.y()) / hk->rect.height())
            : QPointF(-1, -1);
        qCDebug(lcInput) << "down" << id << "hit" << hit << "offset in key" << inKey
                         << "itemRect" << QRectF(position(), size())
                         << "window" << (window() ? window()->geometry() : QRect());
    }
    if (!hit)
        return;

    // Multitouch rollover: a new finger commits keys still held by others.
    for (Pointer &o : m_pointers) {
        if (o.mode == Mode::Tap) {
            activateTap(o);
            o.mode = Mode::Done;
        }
    }
    if (m_popup.open) {
        m_popup.open = false;
    }

    const Key *k = keyFor(p);
    if (!k)
        return;
    m_controller->keyDown(*k);
    if (k->action == KeyAction::Shift) {
        // Shift acts on press so "shift + letter" chords work.
        m_controller->keyActivated(*k);
        p.mode = Mode::Done;
        m_pointers.append(p);
        m_longPressPointer = id;
        m_longPressTimer.start(m_controller->longPressMs() + 150);
        update();
        return;
    }
    if (k->action == KeyAction::Char && m_controller->keyPreviewEnabled())
        showBalloon(*k);
    m_pointers.append(p);
    startLongPress(p);
    update();
}

void KeyboardItem::startLongPress(const Pointer &p)
{
    const Key *k = keyFor(p);
    m_longPressTimer.stop();
    m_repeatTimer.stop();
    if (!k)
        return;
    if (k->action == KeyAction::Backspace) {
        m_longPressPointer = p.id;
        m_longPressTimer.start(kRepeatDelayMs);
    } else if (!k->popup.isEmpty()) {
        m_longPressPointer = p.id;
        m_longPressTimer.start(m_controller->longPressMs());
    }
}

void KeyboardItem::onLongPress()
{
    Pointer *p = pointer(m_longPressPointer);
    if (!p || !m_controller)
        return;
    const Key *k = keyFor(*p);
    if (!k)
        return;
    if (k->action == KeyAction::Shift) {
        m_controller->lockShift();
        return;
    }
    if (p->mode != Mode::Tap)
        return;
    if (k->action == KeyAction::Backspace) {
        m_repeatCount = 0;
        onRepeat();
        m_repeatTimer.start();
        return;
    }
    if (!k->popup.isEmpty())
        openPopup(*p);
}

void KeyboardItem::onRepeat()
{
    Pointer *p = pointer(m_longPressPointer);
    if (!p || p->mode != Mode::Tap || !m_controller) {
        m_repeatTimer.stop();
        return;
    }
    ++m_repeatCount;
    if (m_controller->backspaceWordsEnabled() && now() - p->t0 >= kWordDeleteAfterMs) {
        // The first word goes as soon as the threshold is reached.
        if (m_wordRepeatTick++ % kWordRepeatTicks == 0)
            m_controller->deleteWordsBackward(1);
    } else {
        m_wordRepeatTick = 0;
        m_controller->backspaceRepeat(1);
    }
}

void KeyboardItem::openPopup(Pointer &p)
{
    const Key *k = keyFor(p);
    if (!k)
        return;
    hideBalloon();
    m_popup = Popup();
    m_popup.open = true;
    m_popup.pointer = p.id;
    m_popup.row = p.row;
    m_popup.col = p.col;
    m_popup.items = k->popup;
    m_popup.t0 = now();

    const qreal cellW = qMax(k->rect.width() * 0.92, m_fonts.popup.pixelSize() * 1.7);
    const qreal cellH = k->rect.height() * 0.95;
    const int maxCols = qMax(1, int(width() / cellW));
    const int n = m_popup.items.size();
    const int cols = qMin(n, maxCols);
    const int rows = (n + cols - 1) / cols;
    const qreal pw = cols * cellW, ph = rows * cellH;
    QRectF pr(k->rect.center().x() - cellW / 2, k->rect.top() - ph - Paths::dp(2), pw, ph);
    // Keep the first item above the finger when possible, then clamp.
    if (pr.right() > width())
        pr.moveRight(width());
    if (pr.left() < 0)
        pr.moveLeft(0);
    m_popup.rect = pr;
    for (int i = 0; i < n; ++i) {
        const int r = i / cols, c = i % cols;
        // Row 0 is the one closest to the key (bottom).
        m_popup.cells.append(QRectF(pr.left() + c * cellW, pr.bottom() - (r + 1) * cellH, cellW, cellH));
    }
    m_popup.selected = 0;
    p.mode = Mode::Popup;
    if (m_controller)
        m_controller->keyDown(*k);
    update();
}

void KeyboardItem::updatePopupSelection(const QPointF &pos)
{
    int best = m_popup.selected;
    qreal bestD = 1e18;
    for (int i = 0; i < m_popup.cells.size(); ++i) {
        const QPointF c = m_popup.cells[i].center();
        const qreal dx = pos.x() - c.x(), dy = (pos.y() - c.y()) * 0.5;
        const qreal d = dx * dx + dy * dy;
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    if (best != m_popup.selected) {
        m_popup.selected = best;
        update();
    }
}

void KeyboardItem::showBalloon(const Key &k)
{
    m_balloon.visible = true;
    m_balloon.keyRect = k.rect;
    m_balloon.text = m_controller->shifted() && k.label.isEmpty() ? k.shiftedText(m_controller->locale())
                                                                  : k.displayLabel(false);
    m_balloon.t0 = now();
    m_balloon.tHide = -1;
}

void KeyboardItem::hideBalloon()
{
    if (!m_balloon.visible)
        return;
    m_balloon.visible = false;
    m_balloon.tHide = now();
    update();
}

void KeyboardItem::pointerMove(int id, const QPointF &pos, const QPointF &screenPos)
{
    Pointer *p = pointer(id);
    if (!p || !m_controller)
        return;
    const QPointF screenDelta = screenPos - p->screenLast;
    p->screenLast = screenPos;
    p->pos = pos;
    const Layer &layer = m_controller->layer();
    const QSizeF unit = layer.rows.isEmpty() || layer.rows.first().isEmpty()
                            ? QSizeF(40, 50)
                            : QSizeF(keyAreaRect().width() / layer.unitsWide, layer.rows.first().first().rect.height());
    const QPointF d = pos - p->start;

    // Swipe down to hide: from the suggestion bar, or any key that is not
    // part of swipe typing; mostly vertical.
    // (Shift already acted on press, so its pointer is Done.)
    const Key *pk = p->mode == Mode::Suggestion ? nullptr : keyFor(*p);
    const bool shiftPress = p->mode == Mode::Done && pk && pk->action == KeyAction::Shift;
    if ((p->mode == Mode::Tap || p->mode == Mode::Suggestion || shiftPress) && m_pointers.size() == 1
        && d.y() > unit.height() * 0.5 && d.y() > 2 * qAbs(d.x())) {
        const Key *k = pk;
        if (p->mode == Mode::Suggestion || (k && !(k->isLetter && m_controller->swipeEnabled()))) {
            p->mode = Mode::HideDrag;
            m_longPressTimer.stop();
            m_repeatTimer.stop();
            hideBalloon();
            m_hideReturnT0 = -1;
        }
    }

    switch (p->mode) {
    case Mode::HideDrag:
        m_hideOffset = qMax<qreal>(0, d.y());
        update();
        break;
    case Mode::Tap: {
        const Key *k = keyFor(*p);
        if (!k)
            break;
        const qreal dist = std::hypot(d.x(), d.y());
        if (k->isLetter && m_pointers.size() == 1 && m_controller->swipeEnabled() && dist > unit.width() * 0.55) {
            p->mode = Mode::Swipe;
            m_longPressTimer.stop();
            hideBalloon();
            p->path = {p->start, pos};
            m_trail = {{p->start, now()}, {pos, now()}};
            m_trailLive = true;
            p->lastSend = now();
            m_controller->swipeUpdated(p->path);
            update();
            break;
        }
        if (k->action == KeyAction::Space && qAbs(d.x()) > unit.width() * 0.5) {
            p->mode = Mode::SpaceDrag;
            m_longPressTimer.stop();
            break;
        }
        if (k->action == KeyAction::Backspace && d.x() < -unit.width() * 0.5) {
            p->mode = Mode::BackspaceDrag;
            m_longPressTimer.stop();
            m_repeatTimer.stop();
            break;
        }
        // Sliding onto another key retargets the press.
        int r = -1, c = -1;
        if (layer.hit(pos, &r, &c) && (r != p->row || c != p->col)) {
            p->row = r;
            p->col = c;
            if (const Key *nk = keyFor(*p)) {
                if (nk->action == KeyAction::Char && m_controller->keyPreviewEnabled())
                    showBalloon(*nk);
                else
                    hideBalloon();
            }
            startLongPress(*p);
            update();
        }
        break;
    }
    case Mode::Swipe: {
        const QPointF last = p->path.last();
        if (std::hypot(pos.x() - last.x(), pos.y() - last.y()) >= 2.0) {
            p->path.append(pos);
            m_trail.append({pos, now()});
            update();
        }
        if (now() - p->lastSend >= 40) {
            p->lastSend = now();
            m_controller->swipeUpdated(p->path);
        }
        break;
    }
    case Mode::SpaceDrag: {
        const int steps = int(d.x() / (unit.width() * 0.45));
        if (steps != p->cursorSent) {
            m_controller->moveCursor(steps - p->cursorSent);
            p->cursorSent = steps;
        }
        break;
    }
    case Mode::BackspaceDrag:
        p->words = d.x() < -unit.width() * 0.5 ? 1 + int((-d.x() - unit.width() * 0.5) / unit.width()) : 0;
        break;
    case Mode::Popup:
        updatePopupSelection(pos);
        break;
    case Mode::Suggestion: {
        const int s = suggestionAt(pos);
        if (s != p->suggestion) {
            p->suggestion = s;
            update();
        }
        break;
    }
    case Mode::Resize: {
        const QSize screen = m_controller->screenSize();
        if (screen.isEmpty())
            break;
        const bool center = m_controller->alignment() == QLatin1String("center");
        const qreal k = center ? 2.0 : 1.0;
        switch (p->zone) {
        case ResizeZone::Height:
            m_controller->resizeBy(-screenDelta.y() / screen.height(), 0, false);
            break;
        case ResizeZone::Left:
            m_controller->resizeBy(-screenDelta.y() / screen.height(), -k * screenDelta.x() / screen.width(), true);
            break;
        case ResizeZone::Right:
            m_controller->resizeBy(-screenDelta.y() / screen.height(), k * screenDelta.x() / screen.width(), false);
            break;
        case ResizeZone::Done:
            break;
        }
        break;
    }
    case Mode::Done:
        break;
    }
}

void KeyboardItem::activateTap(Pointer &p)
{
    const Key *k = keyFor(p);
    if (!k)
        return;
    m_controller->keyActivated(*k);
}

void KeyboardItem::pointerUp(int id, const QPointF &pos)
{
    Pointer *pp = pointer(id);
    if (!pp || !m_controller) {
        removePointer(id);
        return;
    }
    Pointer p = *pp;
    removePointer(id);
    if (m_longPressPointer == id) {
        m_longPressTimer.stop();
        m_repeatTimer.stop();
        m_longPressPointer = -1;
    }

    switch (p.mode) {
    case Mode::Tap: {
        hideBalloon();
        // A completed backspace auto-repeat should not delete one more char.
        const Key *k = keyFor(p);
        if (k && !(k->action == KeyAction::Backspace && m_repeatCount > 0 && now() - p.t0 > kRepeatDelayMs))
            activateTap(p);
        m_repeatCount = 0;
        break;
    }
    case Mode::Swipe:
        p.path.append(pos);
        m_trailLive = false;
        m_controller->swipeFinished(p.path);
        break;
    case Mode::BackspaceDrag:
        if (p.words > 0)
            m_controller->deleteWordsBackward(p.words);
        break;
    case Mode::Popup: {
        const Key *k = m_controller->layer().keyAt(m_popup.row, m_popup.col);
        const bool cancelled = k && pos.y() > k->rect.bottom() + k->rect.height();
        if (k && !cancelled && m_popup.selected >= 0 && m_popup.selected < m_popup.items.size())
            m_controller->keyActivated(*k, m_popup.items[m_popup.selected]);
        m_popup.open = false;
        break;
    }
    case Mode::Suggestion: {
        const int s = suggestionAt(pos);
        if (s >= 0 && s == p.suggestion)
            m_controller->suggestionActivated(s);
        break;
    }
    case Mode::Resize:
        if (p.zone == ResizeZone::Done && resizeDoneRect().adjusted(-12, -12, 12, 12).contains(pos))
            m_controller->setResizeMode(false);
        break;
    case Mode::HideDrag:
        if (pos.y() - p.start.y() >= hideThreshold()) {
            m_hideOffset = 0;
            m_controller->hideKeyboard();
        } else {
            m_hideReturnFrom = m_hideOffset;
            m_hideReturnT0 = now();
            m_hideOffset = 0;
        }
        break;
    case Mode::SpaceDrag:
    case Mode::Done:
        break;
    }
    update();
}

qreal KeyboardItem::hideThreshold() const
{
    return qMax<qreal>(Paths::dp(40), height() * 0.2);
}
