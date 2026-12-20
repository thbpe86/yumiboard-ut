#include "inputmethod.h"

#include <cmath>

#include "feedback.h"
#include "keyboard/keyboardcontroller.h"
#include "lomiriosksettings.h"
#include "render/keyboarditem.h"
#include "settings.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QProcess>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegion>
#include <QScreen>
#include <QSurfaceFormat>

#include <maliit/plugins/abstractinputmethodhost.h>
#include <QLoggingCategory>

// Enable with QT_LOGGING_RULES="yumiboard.plugin.debug=true" (see README).
Q_LOGGING_CATEGORY(lcPlugin, "yumiboard.plugin", QtInfoMsg)

InputMethod::InputMethod(MAbstractInputMethodHost *host)
    : MAbstractInputMethod(host)
{
    m_settings = new Settings(this, true);
    m_feedback = new Feedback(this);
    m_controller = new KeyboardController(m_settings, nullptr, this, true);
    m_controller->setSink(this);
    m_controller->setFeedback(m_feedback);

    m_window = new QQuickWindow;
    QSurfaceFormat fmt = m_window->format();
    fmt.setAlphaBufferSize(8);
    m_window->setFormat(fmt);
    m_window->setColor(Qt::transparent);
    m_window->setFlags(Qt::WindowDoesNotAcceptFocus);
    m_window->setTitle(QStringLiteral("YumiBoard"));

    m_container = new QQuickItem(m_window->contentItem());
    m_item = new KeyboardItem(m_container);
    m_item->setController(m_controller);

    host->registerWindow(m_window, Maliit::PositionCenterBottom);
    if (isMirClient()) {
        // ubuntumirclient asks Mir for an input-method window with this magic
        // window type (as lomiri-keyboard does); it replaces maliit's flags.
        m_window->setFlags(static_cast<Qt::WindowFlags>(0x00000080 | Qt::Window));
    }

    connect(m_controller, &KeyboardController::sizeChanged, this, &InputMethod::relayout);
    m_osk = new LomiriOskSettings(this);
    connect(m_osk, &LomiriOskSettings::changed, this, &InputMethod::relayout);
    m_focusLostTimer.setSingleShot(true);
    m_focusLostTimer.setInterval(150);
    connect(&m_focusLostTimer, &QTimer::timeout, this, [this] {
        // Not every client asks to hide the keyboard when its field loses
        // focus, so do it here and tell the client we did.
        if (m_visible) {
            qCDebug(lcPlugin) << "hiding: editor lost focus";
            hideKeyboard();
        }
    });
    // The shell decides the surface's final size (Lomiri keeps the indicator
    // panel out of it), so lay out against whatever size the window gets.
    connect(m_window, &QWindow::widthChanged, this, &InputMethod::relayout);
    connect(m_window, &QWindow::heightChanged, this, &InputMethod::relayout);
    if (QScreen *s = m_window->screen()) {
        connect(s, &QScreen::geometryChanged, this, &InputMethod::relayout);
        connect(s, &QScreen::orientationChanged, this, &InputMethod::relayout);
        s->setOrientationUpdateMask(Qt::PortraitOrientation | Qt::LandscapeOrientation
                                    | Qt::InvertedPortraitOrientation | Qt::InvertedLandscapeOrientation);
    }
    relayout();
}

// On Mir, maliit's platform layer ignores setScreenRegion, so the
// full-screen window would swallow every touch: the plugin sets the input
// mask itself there. (xcb and wayland are handled by maliit.)
bool InputMethod::isMirClient()
{
    static const bool mir = QGuiApplication::platformName() == QLatin1String("ubuntumirclient");
    return mir;
}

InputMethod::~InputMethod()
{
    delete m_window;
}

// Which way the keyboard content must be rotated inside the (unrotated,
// full-screen) window. YUMIBOARD_ROTATION=screen|app|none selects the source
// so the behaviour can be checked on each device during bring-up.
int InputMethod::rotationAngle() const
{
    static const QByteArray mode = qgetenv("YUMIBOARD_ROTATION");
    if (mode == "none")
        return 0;
    if (mode == "app")
        return m_appAngle;
    QScreen *s = m_window->screen();
    if (!s)
        return 0;
    return s->angleBetween(s->primaryOrientation(), s->orientation());
}

void InputMethod::relayout()
{
    QScreen *screen = m_window->screen();
    if (!screen)
        return;
    const QRect sg = screen->geometry();
    // Ask for the whole screen. On Mir only once, as lomiri-keyboard does:
    // Lomiri sizes the input-method surface itself (without its panel) and
    // ignores later requests, but Qt would still report the requested size,
    // so the keyboard would be laid out for a window taller than the one on
    // screen and every touch would land ~one panel height below the key drawn
    // there (seen after rotating the phone). Elsewhere (X11) the window has to
    // follow screen changes itself.
    if (m_requestedGeometry.isNull() || (!isMirClient() && sg != m_requestedGeometry)) {
        m_requestedGeometry = sg;
        m_window->setGeometry(sg);
    }
    const QSize area = m_window->size().isEmpty() ? sg.size() : m_window->size();
    if (area != m_loggedSize) {
        m_loggedSize = area;
        qCInfo(lcPlugin) << "screen" << sg << "dpr" << screen->devicePixelRatio()
                         << "window" << m_window->geometry() << "laying out in" << area;
    }

    const int angle = ((rotationAngle() % 360) + 360) % 360;
    const bool swapped = angle == 90 || angle == 270;
    const QSize logical = swapped ? area.transposed() : area;

    m_container->setSize(logical);
    m_container->setPosition(QPointF((area.width() - logical.width()) / 2.0, (area.height() - logical.height()) / 2.0));
    m_container->setTransformOrigin(QQuickItem::Center);
    m_container->setRotation(angle);

    // Physical density, for sensible key sizes on large screens (0 = unknown).
    // Only trusted when the surface really is on that screen: docked to a
    // monitor, Lomiri shows the keyboard on the phone (its virtual touchpad)
    // while Qt may still report the monitor as our screen.
    const QSizeF mm = screen->physicalSize();
    const bool onThisScreen = (qAbs(area.width() - sg.width()) <= 1 && area.height() <= sg.height())
        || (qAbs(area.width() - sg.height()) <= 1 && area.height() <= sg.width() && area.width() > area.height());
    const qreal pxPerMm = onThisScreen && mm.width() > 0 && mm.height() > 0
        ? std::hypot(sg.width(), sg.height()) / std::hypot(mm.width(), mm.height())
        : 0.0;
    m_controller->setScreen(logical, logical.width() > logical.height(), pxPerMm);
    const QSizeF kb = m_controller->keyboardSize();
    qreal x = (logical.width() - kb.width()) / 2.0;
    qreal y = logical.height() - kb.height();
    const QString align = m_controller->alignment();
    if (m_controller->isFloatingPad()) {
        // Centred card, off the bottom edge (and clear of rounded corners).
        y -= KeyboardController::floatingMargin() + m_controller->bottomPadding();
    } else if (align == QLatin1String("left")) {
        x = 0;
    } else if (align == QLatin1String("right")) {
        x = logical.width() - kb.width();
    }
    m_item->setPosition(QPointF(x, y));
    m_item->setSize(kb);

    if (m_visible) {
        const QRect area = m_item->mapRectToScene(QRectF(QPointF(0, 0), kb)).toAlignedRect();
        qCDebug(lcPlugin) << "input region" << area << "window" << m_window->geometry();
        if (isMirClient())
            m_window->setMask(QRegion(area));
        inputMethodHost()->setScreenRegion(QRegion(area), m_window);
        // Desktop mode (Lomiri's disable-height): report no height, so apps
        // keep their size and the keyboard floats over them.
        const bool noHeight = m_osk->disableHeight();
        qCDebug(lcPlugin) << "reported area" << (noHeight ? QRect() : area);
        inputMethodHost()->setInputMethodArea(noHeight ? QRegion() : QRegion(area), m_window);
    }
}

void InputMethod::readEditorState()
{
    MAbstractInputMethodHost *host = inputMethodHost();
    EditorState s;
    bool valid = false;
    const int type = host->contentType(valid);
    if (valid) {
        switch (type) {
        case Maliit::NumberContentType: s.contentType = ContentType::Number; break;
        case Maliit::PhoneNumberContentType: s.contentType = ContentType::Phone; break;
        case Maliit::EmailContentType: s.contentType = ContentType::Email; break;
        case Maliit::UrlContentType: s.contentType = ContentType::Url; break;
        default: s.contentType = ContentType::Text; break;
        }
    }
    valid = false;
    const bool hidden = host->hiddenText(valid);
    if (valid && hidden) {
        s.hiddenText = true;
        if (s.contentType == ContentType::Text)
            s.contentType = ContentType::Password;
    }
    valid = false;
    const bool prediction = host->predictionEnabled(valid);
    s.predictionAllowed = !valid || prediction;
    valid = false;
    const bool correction = host->correctionEnabled(valid);
    s.correctionAllowed = !valid || correction;
    valid = false;
    const bool caps = host->autoCapitalizationEnabled(valid);
    s.autoCapsAllowed = !valid || caps;
    qCDebug(lcPlugin) << "editor: contentType" << type << "-> " << int(s.contentType) << "hidden" << s.hiddenText
                      << "prediction" << s.predictionAllowed << "correction" << s.correctionAllowed;
    m_controller->setEditorState(s);
}

void InputMethod::show()
{
    qCDebug(lcPlugin) << "show; app priority:" << m_appPriority;
    if (m_appPriority)
        return;
    m_focusLostTimer.stop();
    readEditorState();
    m_visible = true;
    relayout();
    m_window->show();
}

void InputMethod::hide()
{
    qCDebug(lcPlugin) << "hide; visible:" << m_visible;
    if (!m_visible)
        return;
    m_focusLostTimer.stop();
    m_controller->finishComposing();
    m_controller->setResizeMode(false);
    m_visible = false;
    m_window->hide();
    inputMethodHost()->setScreenRegion(QRegion(), m_window);
    inputMethodHost()->setInputMethodArea(QRegion(), m_window);
}

void InputMethod::update()
{
    readEditorState();
    m_controller->editorTextChanged();
}

void InputMethod::reset()
{
    m_preedit.clear();
    m_controller->reset();
}

void InputMethod::handleFocusChange(bool focusIn)
{
    qCDebug(lcPlugin) << "focus" << focusIn;
    if (focusIn) {
        m_focusLostTimer.stop();
    } else {
        m_controller->finishComposing();
        m_focusLostTimer.start();
    }
}

void InputMethod::handleClientChange()
{
    m_controller->finishComposing();
    // A new app gets the keyboard only if it focuses a field (focus-in
    // cancels this).
    m_focusLostTimer.start();
}

void InputMethod::handleVisualizationPriorityChange(bool priority)
{
    qCDebug(lcPlugin) << "app visualization priority" << priority;
    m_appPriority = priority;
    if (priority)
        hide();
}

void InputMethod::handleAppOrientationChanged(int angle)
{
    m_appAngle = angle;
    relayout();
}

QList<MAbstractInputMethod::MInputMethodSubView> InputMethod::subViews(Maliit::HandlerState state) const
{
    QList<MInputMethodSubView> out;
    if (state != Maliit::OnScreen)
        return out;
    for (const QString &l : m_settings->languages())
        out.append({l, l});
    return out;
}

void InputMethod::setActiveSubView(const QString &subViewId, Maliit::HandlerState state)
{
    if (state == Maliit::OnScreen && m_settings->languages().contains(subViewId))
        m_settings->set(SettingKey::ActiveLanguage, subViewId);
}

QString InputMethod::activeSubView(Maliit::HandlerState) const
{
    return m_controller->locale();
}

// ---------------------------------------------------------------------------
// TextSink

void InputMethod::commitText(const QString &text, int replaceStart, int replaceLength)
{
    m_preedit.clear();
    qCDebug(lcPlugin) << "commit length" << text.size() << "replace" << replaceStart << replaceLength;
    inputMethodHost()->sendCommitString(text, replaceStart, replaceLength, -1);
}

void InputMethod::setPreedit(const QString &text)
{
    m_preedit = text;
    qCDebug(lcPlugin) << "preedit length" << text.size();
    QList<Maliit::PreeditTextFormat> formats;
    if (!text.isEmpty())
        formats.append(Maliit::PreeditTextFormat(0, text.length(), Maliit::PreeditDefault));
    inputMethodHost()->sendPreeditString(text, formats, 0, 0, text.length());
}

void InputMethod::sendKey(Qt::Key key, Qt::KeyboardModifiers modifiers)
{
    QString text;
    if (key == Qt::Key_Return)
        text = QStringLiteral("\r");
    else if (key == Qt::Key_Tab)
        text = QStringLiteral("\t");
    qCDebug(lcPlugin) << "key" << Qt::Key(key) << modifiers;
    QKeyEvent press(QEvent::KeyPress, key, modifiers, text);
    inputMethodHost()->sendKeyEvent(press, Maliit::EventRequestBoth);
    QKeyEvent release(QEvent::KeyRelease, key, modifiers, text);
    inputMethodHost()->sendKeyEvent(release, Maliit::EventRequestBoth);
}

bool InputMethod::surroundingText(QString *text, int *cursor)
{
    QString t;
    int c = 0;
    if (!inputMethodHost()->surroundingText(t, c))
        return false;
    *text = t;
    *cursor = c;
    return true;
}

void InputMethod::hideKeyboard()
{
    inputMethodHost()->notifyImInitiatedHiding();
    hide();
}

void InputMethod::openSettings()
{
    hideKeyboard();
    const QString url = QStringLiteral("appid://%1/current-user-version")
                            .arg(QStringLiteral(YUMIBOARD_SETTINGS_APP_ID).replace(QLatin1Char('_'), QLatin1Char('/')));
    if (!QProcess::startDetached(QStringLiteral("lomiri-url-dispatcher"), {url}))
        QProcess::startDetached(QStringLiteral("url-dispatcher"), {url});
}
