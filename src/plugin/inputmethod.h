#pragma once

#include "keyboard/textsink.h"

#include <QRect>
#include <QTimer>
#include <maliit/plugins/abstractinputmethod.h>

class Feedback;
class KeyboardController;
class KeyboardItem;
class LomiriOskSettings;
class QQuickItem;
class QQuickWindow;
class Settings;

// Bridges Maliit and the keyboard:
//  * editor state (content type, hints, surrounding text) -> KeyboardController
//  * KeyboardController output (TextSink) -> MAbstractInputMethodHost
//  * owns a transparent, full-screen QQuickWindow that hosts one KeyboardItem
//    (no QML engine is created by the plugin at all).
class InputMethod : public MAbstractInputMethod, public TextSink
{
    Q_OBJECT
public:
    explicit InputMethod(MAbstractInputMethodHost *host);
    ~InputMethod() override;

    // MAbstractInputMethod
    void show() override;
    void hide() override;
    void update() override;
    void reset() override;
    void handleFocusChange(bool focusIn) override;
    void handleVisualizationPriorityChange(bool priority) override;
    void handleAppOrientationChanged(int angle) override;
    void handleClientChange() override;
    QList<MInputMethodSubView> subViews(Maliit::HandlerState state = Maliit::OnScreen) const override;
    void setActiveSubView(const QString &subViewId, Maliit::HandlerState state = Maliit::OnScreen) override;
    QString activeSubView(Maliit::HandlerState state = Maliit::OnScreen) const override;

    // TextSink
    void commitText(const QString &text, int replaceStart = 0, int replaceLength = 0) override;
    void setPreedit(const QString &text) override;
    void sendKey(Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) override;
    bool surroundingText(QString *text, int *cursor) override;
    void hideKeyboard() override;
    void openSettings() override;

private:
    void relayout();
    void readEditorState();
    int rotationAngle() const;
    static bool isMirClient();

    Settings *m_settings = nullptr;
    Feedback *m_feedback = nullptr;
    KeyboardController *m_controller = nullptr;
    QQuickWindow *m_window = nullptr;
    QQuickItem *m_container = nullptr;
    KeyboardItem *m_item = nullptr;
    LomiriOskSettings *m_osk = nullptr;
    bool m_visible = false;
    QRect m_requestedGeometry; // what we last asked the shell for
    QSize m_loggedSize;
    bool m_appPriority = false;
    // Hides the keyboard shortly after the editor loses focus, unless focus
    // comes straight back (moving to another field must not flicker).
    QTimer m_focusLostTimer;
    int m_appAngle = 0;
    QString m_preedit;
};
