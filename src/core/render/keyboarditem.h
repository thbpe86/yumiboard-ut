#pragma once

#include "glyphatlas.h"
#include "layout/layout.h"

#include <QElapsedTimer>
#include <QFont>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>
#include <QVariantMap>

class KeyboardController;
class Settings;

// The whole keyboard as a single scene-graph item.
//
// * Rendering: one batched geometry for every rounded rect (keys, shadows,
//   suggestion bar, popups) and one for every label (glyph atlas). No QML
//   items, bindings or JavaScript are involved while typing.
// * Input: touch and mouse are handled here directly (multitouch rollover,
//   long-press popups, swipe detection, space-bar cursor drag, backspace word
//   drag, resize handles) and forwarded to KeyboardController.
// * Animation: key preview, popups and the swipe trail are animated from a
//   monotonic clock inside updatePaintNode, one frame at a time.
class KeyboardItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(KeyboardController *controller READ controller WRITE setController NOTIFY controllerChanged)
    Q_PROPERTY(bool demo READ demo WRITE setDemo NOTIFY demoChanged)
    Q_PROPERTY(QVariantMap themeValues READ themeValues WRITE setThemeValues NOTIFY themeValuesChanged)
    Q_PROPERTY(bool themeDark READ themeDark WRITE setThemeDark NOTIFY themeValuesChanged)
    // Demo mode: the settings to follow (the settings app's own instance, so
    // every change shows immediately). Unset: built-in defaults.
    Q_PROPERTY(QObject *settings READ settings WRITE setSettings NOTIFY settingsChanged)
    // Demo mode: show the keyboard as in landscape (no number row).
    Q_PROPERTY(bool landscape READ landscape WRITE setLandscape NOTIFY landscapeChanged)
    // Pixels per dp, for sizing a preview like the real keyboard.
    Q_PROPERTY(qreal dpScale READ dpScale CONSTANT)

public:
    explicit KeyboardItem(QQuickItem *parent = nullptr);
    ~KeyboardItem() override;

    KeyboardController *controller() const { return m_controller; }
    void setController(KeyboardController *c);

    // Demo mode: owns an engine-less controller (theme editor preview).
    bool demo() const { return m_demo; }
    void setDemo(bool on);

    QVariantMap themeValues() const { return m_themeValues; }
    void setThemeValues(const QVariantMap &v);
    bool themeDark() const { return m_themeDark; }
    void setThemeDark(bool d);
    QObject *settings() const;
    void setSettings(QObject *s);
    bool landscape() const { return m_landscape; }
    void setLandscape(bool on);
    qreal dpScale() const;

    QRectF keyAreaRect() const;
    QRectF suggestionBarRect() const;

Q_SIGNALS:
    void controllerChanged();
    void demoChanged();
    void landscapeChanged();
    void themeValuesChanged();
    void settingsChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void componentComplete() override;
    void updatePolish() override;
    void geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void touchEvent(QTouchEvent *event) override;
    void touchUngrabEvent() override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;

private:
    enum class Mode { Tap, Swipe, SpaceDrag, BackspaceDrag, Popup, Suggestion, Resize, HideDrag, Done };
    enum class ResizeZone { Height, Left, Right, Done };

    struct Pointer {
        int id = 0;
        QPointF start, pos;
        QPointF screenLast;
        qint64 t0 = 0;
        int row = -1, col = -1;
        Mode mode = Mode::Tap;
        QVector<QPointF> path;
        qint64 lastSend = 0;
        int cursorSent = 0;
        int words = 0;
        int suggestion = -1;
        ResizeZone zone = ResizeZone::Height;
    };

    struct Popup {
        bool open = false;
        int pointer = -1;
        int row = -1, col = -1;
        QStringList items;      // what will be committed (base case)
        QVector<QRectF> cells;
        QRectF rect;
        int selected = 0;
        qint64 t0 = 0;
    };

    struct Balloon {
        bool visible = false;
        QRectF keyRect;
        QString text;
        qint64 t0 = 0;
        qint64 tHide = -1;
    };

    struct TrailPoint {
        QPointF p;
        qint64 t;
    };

    void pointerDown(int id, const QPointF &pos, const QPointF &screenPos);
    void pointerMove(int id, const QPointF &pos, const QPointF &screenPos);
    void pointerUp(int id, const QPointF &pos);
    void cancelAll();
    Pointer *pointer(int id);
    void removePointer(int id);
    const Key *keyFor(const Pointer &p) const;
    void activateTap(Pointer &p);
    void startLongPress(const Pointer &p);
    void onLongPress();
    void onRepeat();
    void openPopup(Pointer &p);
    void updatePopupSelection(const QPointF &pos);
    void showBalloon(const Key &k);
    void hideBalloon();
    int suggestionAt(const QPointF &pos) const;
    ResizeZone resizeZoneAt(const QPointF &pos) const;
    QRectF resizeDoneRect() const;

    void onLayerChanged();
    void onThemeChanged();
    void onSuggestionsChanged();
    void relayout();
    void scheduleFrame();
    qint64 now() const { return m_clock.elapsed(); }

    // rendering helpers
    struct Fonts {
        QFont label, small, hint, preview, popup, suggestion, suggestionBold;
        qreal icon = 16;
    };
    void computeFonts();
    void createDemoController();
    QString labelKey(const Key &k, bool shifted) const;
    Icon iconFor(const Key &k) const;
    bool hasIcon(const Key &k) const;

    QPointer<KeyboardController> m_controller;
    KeyboardController *m_ownController = nullptr;
    bool m_demo = false;
    bool m_landscape = false;
    QPointer<Settings> m_demoSettings;
    QVariantMap m_themeValues;
    bool m_themeDark = false;

    QVector<Pointer> m_pointers;
    QTimer m_longPressTimer;
    int m_longPressPointer = -1;
    QTimer m_repeatTimer;
    int m_repeatCount = 0;
    int m_wordRepeatTick = 0;
    // Swipe down to hide: the keyboard follows the finger, then hides or
    // springs back.
    qreal m_hideOffset = 0;
    qreal m_hideReturnFrom = 0;
    qint64 m_hideReturnT0 = -1;
    qreal hideThreshold() const;
    Popup m_popup;
    Balloon m_balloon;
    QVector<TrailPoint> m_trail;
    bool m_trailLive = false;
    QElapsedTimer m_clock;

    Fonts m_fonts;
    GlyphAtlas m_atlas;
    GlyphAtlas m_sugAtlas;
    bool m_atlasDirty = true;
    bool m_sugAtlasDirty = true;
    QImage m_bgImage;
    int m_bgVersion = 0;
    QString m_bgPath;
    bool m_frameQueued = false;
};
