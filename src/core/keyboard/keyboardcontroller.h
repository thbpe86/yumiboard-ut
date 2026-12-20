#pragma once

#include "engine/engine.h"
#include "layout/layout.h"
#include "packs/packregistry.h"
#include "theme/theme.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QTimer>

class Feedback;
class Settings;
class TextSink;
class ThemeStore;

struct EditorState {
    ContentType contentType = ContentType::Text;
    bool predictionAllowed = true;
    bool correctionAllowed = true;
    bool autoCapsAllowed = true;
    bool hiddenText = false;

    bool operator==(const EditorState &o) const
    {
        return contentType == o.contentType && predictionAllowed == o.predictionAllowed
            && correctionAllowed == o.correctionAllowed && autoCapsAllowed == o.autoCapsAllowed
            && hiddenText == o.hiddenText;
    }
    bool operator!=(const EditorState &o) const { return !(*this == o); }
};

struct SuggestionItem {
    QString text;     // what is shown
    QString commit;   // what is inserted
    bool highlight = false;
};

// The keyboard's brain: owns layout/shift/layer state, turns key activations
// and swipes into text operations on a TextSink, and talks to the engine
// thread for predictions and swipe decoding. Rendering and touch handling
// live in KeyboardItem, which calls the slots below.
class KeyboardController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool resizeMode READ resizeMode WRITE setResizeMode NOTIFY resizeModeChanged)

public:
    enum class Shift { Off, Once, Locked };

    // Pass `settings` = nullptr to use defaults (theme editor previews).
    explicit KeyboardController(Settings *settings, ThemeStore *themes, QObject *parent = nullptr,
                                bool withEngine = true);
    ~KeyboardController() override;

    void setSink(TextSink *sink) { m_sink = sink; }
    void setFeedback(Feedback *f);

    // Settings-app preview: no text field, so the suggestion bar shows sample
    // words (following the suggestion settings) instead of predictions.
    void setPreview(bool on);
    bool preview() const { return m_preview; }

    // ---- state read by KeyboardItem ---------------------------------------
    const Layer &layer() const { return m_layer; }
    Shift shift() const { return m_shift; }
    bool shifted() const { return m_shift != Shift::Off && m_layer.id == LayerId::Letters; }
    const Theme &theme() const { return m_theme; }
    const QVector<SuggestionItem> &suggestions() const { return m_suggestions; }
    bool suggestionBarVisible() const;
    bool swipeEnabled() const;
    bool swipeTrailEnabled() const;
    bool keyPreviewEnabled() const;
    int longPressMs() const;
    bool backspaceWordsEnabled() const;
    QString spaceLabel() const;
    QString locale() const { return m_language; }
    bool resizeMode() const { return m_resizeMode; }
    bool isRtl() const { return m_letters.isRtl(); }

    // Geometry of the key area changed: re-place keys, refresh swipe key map.
    void setKeyArea(const QRectF &area);
    QRectF keyArea() const { return m_keyArea; }

    // ---- input from the editor (plugin) -----------------------------------
    void setEditorState(const EditorState &s);
    void reset();          // editor reset: drop composing state
    void finishComposing(); // keyboard hidden / focus lost: commit the word as typed
    void editorTextChanged();

    // ---- input from KeyboardItem ------------------------------------------
    void keyDown(const Key &key);
    void keyActivated(const Key &key, const QString &popupText = QString());
    void backspaceRepeat(int count);
    void swipeUpdated(const QVector<QPointF> &path);
    void swipeFinished(const QVector<QPointF> &path);
    void suggestionActivated(int index);
    void hideKeyboard(); // swipe down, or the long-press menu
    void moveCursor(int steps);       // space-bar drag (negative = left)
    void deleteWordsBackward(int n);  // backspace drag
    Q_INVOKABLE void setResizeMode(bool on);
    void lockShift();                 // long-press on shift = caps lock
    // Live theme preview (theme editor); overrides the configured theme.
    void setThemeOverride(const Theme &t);
    void clearThemeOverride();
    // Resize handle drag, in fractions of the screen (deltas).
    void resizeBy(qreal dHeight, qreal dWidth, bool fromLeft);
    // pxPerMm: physical density of the screen (0 = unknown). Caps the number
    // pad's key height on large screens (convergence, external monitors).
    void setScreen(const QSize &size, bool landscape, qreal pxPerMm = 0);
    // Orientation only (the settings preview): landscape hides the number row.
    void setLandscape(bool landscape);
    // Space kept free under the bottom row (rounded screen corners), in px.
    qreal bottomPadding() const;
    // The number row as shown: the setting, but never in landscape.
    bool numberRowShown() const;
    QSize screenSize() const { return m_screen; }
    bool landscape() const { return m_landscape; }

    // Keyboard size the host should use (pixels).
    QSizeF keyboardSize() const;
    // Number and phone pads: as tall as their rows need (letter rows + 20%),
    // with keys no wider than the pad needs.
    bool isCompactPad() const;
    // A number pad that does not need the full width floats as a rounded
    // card, centred, lifted off the bottom edge by floatingMargin().
    bool isFloatingPad() const;
    static qreal floatingMargin();
    static qreal floatingRadius();
    static qreal floatingInset(); // keys' distance from the card's edge
    static qreal suggestionBarHeight(qreal keyboardHeight);
    QString alignment() const;

Q_SIGNALS:
    void layerChanged();
    void shiftChanged();
    void themeChanged();
    void suggestionsChanged();
    void sizeChanged();
    void resizeModeChanged();
    void keyboardHideRequested();

private:
    void applySettings();
    void loadLanguage(const QString &id);
    QString chosenLayout() const;
    void rebuildLayer();
    void setLayerId(LayerId id);
    void setShift(Shift s);
    // onlyOnChange: for maliit's repeated editor updates. Re-evaluate only
    // when the text before the cursor changed, so a Shift the user just
    // pressed (or released) is not overridden.
    void updateAutoCaps(bool onlyOnChange = false);
    QString autoCapsContext() const;
    void commitComposing(bool applyAutocorrect, const QString &separator);
    void insertText(const QString &text);
    void handleSeparator(const QString &sep);
    void requestPredictions();
    void clearSuggestions();
    void showPreviewSuggestions();
    void showSwipeSuggestions(const QVector<SwipeCandidate> &c, bool preview);
    QString previousWord() const;
    QString textBeforeCursor(int max = 64) const;
    bool predictionActive() const;
    bool autocorrectActive() const;
    bool autoCapsActive() const;
    QString caseFor(const QString &word) const;
    void onPredicted(int seq, const PredictionResult &r);
    void onSwipeDecoded(int seq, const QVector<SwipeCandidate> &c, qint64 micros);
    void onSettingChanged(const QString &key);
    void loadTheme();

    Settings *m_settings = nullptr;
    bool m_ownsSettings = false;
    bool m_preview = false;
    ThemeStore *m_themes = nullptr;
    EngineHost *m_engine = nullptr;
    Feedback *m_feedback = nullptr;
    TextSink *m_sink = nullptr;

    QString m_language;
    QString m_layoutId;
    PackInfo m_pack;
    LetterLayout m_letters;
    Layer m_layer;
    LayerId m_layerId = LayerId::Letters;
    Shift m_shift = Shift::Off;
    QElapsedTimer m_lastShiftTap;
    Theme m_theme;
    bool m_themeOverride = false;
    EditorState m_editor;
    QRectF m_keyArea;
    QSize m_screen{720, 1280};
    qreal m_pxPerMm = 0;
    struct PadGeometry {
        QSizeF size;
        bool floating = false;
    };
    PadGeometry padGeometry() const;
    QSizeF fullKeyboardSize() const;
    bool m_landscape = false;
    bool m_resizeMode = false;

    // composing / commit bookkeeping
    QString m_composing;
    QString m_autoCapsContext;     // text before the cursor at the last auto-caps decision
    QString m_lastWord;            // last finished word (context when surrounding text is unavailable)
    struct Undo { QString original, replacement, separator; bool valid = false; } m_undo;
    QString m_autocorrect;         // pending replacement for m_composing
    bool m_autoSpace = false;      // we appended a space after a picked word
    QString m_swipeWord;           // last swiped word (deleted as a whole by backspace)
    int m_swipeWordLen = 0;
    bool m_swipeSpace = false;     // a space was inserted before the swiped word
    bool m_swipePendingSpace = false;
    QElapsedTimer m_lastSpace;

    QVector<SuggestionItem> m_suggestions;
    bool m_suggestionsAreSwipe = false;
    bool m_swipeActive = false;
    bool m_swipeInFlight = false;
    QVector<QPointF> m_pendingSwipePath;
    int m_finalSwipeSeq = -1;
    bool m_resizeDirty = false;
    QTimer m_resizeSaveTimer;
};
