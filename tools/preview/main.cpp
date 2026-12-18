// yumiboard-preview – run the real keyboard on the desktop.
//
//   yumiboard-preview [--size 412x870] [--screenshot out.png] [--type "text"]
//                    [--swipe word]... [--layer symbols] [--theme id]
//
// The mouse acts as a finger (drag to swipe). --type and --swipe drive the
// keyboard programmatically, which makes the binary usable for smoke tests.

#include "engine/dictionary.h"
#include "engine/swipedecoder.h"
#include "feedback.h"
#include "keyboard/keyboardcontroller.h"
#include "keyboard/textsink.h"
#include "render/keyboarditem.h"
#include "settings.h"

#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QTimer>

class PreviewSink : public QObject, public TextSink
{
    Q_OBJECT
    Q_PROPERTY(QString display READ display NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(qreal keyboardWidth READ keyboardWidth NOTIFY geometryChanged)
    Q_PROPERTY(qreal keyboardHeight READ keyboardHeight NOTIFY geometryChanged)
    Q_PROPERTY(qreal keyboardX READ keyboardX NOTIFY geometryChanged)

public:
    explicit PreviewSink(KeyboardController *c) : m_c(c)
    {
        connect(c, &KeyboardController::sizeChanged, this, &PreviewSink::geometryChanged);
    }

    QString text() const { return m_text; }
    QString display() const
    {
        QString before = m_text.left(m_cursor).toHtmlEscaped();
        QString after = m_text.mid(m_cursor).toHtmlEscaped();
        QString pre = m_preedit.isEmpty() ? QString() : QStringLiteral("<u>%1</u>").arg(m_preedit.toHtmlEscaped());
        QString s = before + pre + QStringLiteral("<font color='#e95420'>|</font>") + after;
        return s.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    }
    QString status() const { return m_status; }
    void setStatus(const QString &s) { m_status = s; Q_EMIT changed(); }
    qreal keyboardWidth() const { return m_c->keyboardSize().width(); }
    qreal keyboardHeight() const { return m_c->keyboardSize().height(); }
    qreal keyboardX() const
    {
        const qreal free = m_c->screenSize().width() - keyboardWidth();
        const QString a = m_c->alignment();
        return a == QLatin1String("left") ? 0 : a == QLatin1String("right") ? free : free / 2;
    }

    void commitText(const QString &t, int replaceStart, int replaceLength) override
    {
        m_preedit.clear();
        if (replaceLength > 0) {
            const int start = qBound(0, m_cursor + replaceStart, m_text.size());
            m_text.remove(start, qMin(replaceLength, m_text.size() - start));
            m_cursor = start;
        }
        m_text.insert(m_cursor, t);
        m_cursor += t.size();
        Q_EMIT changed();
    }
    void setPreedit(const QString &t) override { m_preedit = t; Q_EMIT changed(); }
    void sendKey(Qt::Key key, Qt::KeyboardModifiers mods) override
    {
        if (key == Qt::Key_Backspace && m_cursor > 0) {
            int n = 1;
            if (mods & Qt::ControlModifier) {
                int i = m_cursor;
                while (i > 0 && m_text.at(i - 1).isSpace()) --i;
                while (i > 0 && !m_text.at(i - 1).isSpace()) --i;
                n = m_cursor - i;
            }
            m_text.remove(m_cursor - n, n);
            m_cursor -= n;
        } else if (key == Qt::Key_Return) {
            commitText(QStringLiteral("\n"), 0, 0);
        } else if (key == Qt::Key_Tab) {
            commitText(QStringLiteral("\t"), 0, 0);
        } else if (key == Qt::Key_Left) {
            m_cursor = qMax(0, m_cursor - 1);
        } else if (key == Qt::Key_Right) {
            m_cursor = qMin(m_text.size(), m_cursor + 1);
        }
        Q_EMIT changed();
    }
    bool surroundingText(QString *text, int *cursor) override
    {
        *text = m_text;
        *cursor = m_cursor;
        return true;
    }
    void hideKeyboard() override { setStatus(QStringLiteral("(hide requested)")); }
    void openSettings() override { setStatus(QStringLiteral("(settings requested)")); }

Q_SIGNALS:
    void changed();
    void geometryChanged();

private:
    KeyboardController *m_c;
    QString m_text, m_preedit, m_status;
    int m_cursor = 0;
};

// Find the key that types `ch` on the current layer.
static const Key *findKey(const Layer &layer, const QString &ch)
{
    for (const auto &row : layer.rows)
        for (const Key &k : row)
            if (k.action == KeyAction::Char && (k.text == ch || k.text == ch.toLower()))
                return &k;
    return nullptr;
}

// The key whose long-press popup offers `ch` (ß lives on s, for example).
static const Key *findPopupOwner(const Layer &layer, const QString &ch)
{
    for (const auto &row : layer.rows)
        for (const Key &k : row)
            if (k.action == KeyAction::Char && k.popup.contains(ch))
                return &k;
    return nullptr;
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QCommandLineParser p;
    p.addHelpOption();
    QCommandLineOption sizeOpt(QStringLiteral("size"), QStringLiteral("Screen size WxH."), QStringLiteral("size"), QStringLiteral("412x870"));
    QCommandLineOption shotOpt(QStringLiteral("screenshot"), QStringLiteral("Save a screenshot and quit."), QStringLiteral("file"));
    QCommandLineOption typeOpt(QStringLiteral("type"), QStringLiteral("Tap these characters."), QStringLiteral("text"));
    QCommandLineOption swipeOpt(QStringLiteral("swipe"), QStringLiteral("Swipe this word (repeatable)."), QStringLiteral("word"));
    QCommandLineOption layerOpt(QStringLiteral("symbols"), QStringLiteral("Show the symbols layer."));
    QCommandLineOption popupOpt(QStringLiteral("popup"), QStringLiteral("Long-press this key in the screenshot."), QStringLiteral("key"));
    p.addOptions({sizeOpt, shotOpt, typeOpt, swipeOpt, layerOpt, popupOpt});
    p.process(app);

    qmlRegisterType<KeyboardItem>("YumiBoard", 1, 0, "KeyboardItem");
    qmlRegisterUncreatableType<KeyboardController>("YumiBoard", 1, 0, "KeyboardController",
                                                   QStringLiteral("provided by the host"));

    Settings settings;
    Feedback feedback;
    KeyboardController controller(&settings, nullptr);
    controller.setFeedback(&feedback);
    PreviewSink sink(&controller);
    controller.setSink(&sink);
    controller.setEditorState(EditorState());

    const QStringList wh = p.value(sizeOpt).split(QLatin1Char('x'));
    const QSize screen(wh.value(0).toInt(), wh.value(1).toInt());
    controller.setScreen(screen, screen.width() > screen.height());

    QQuickView view;
    view.rootContext()->setContextProperty(QStringLiteral("sink"), &sink);
    view.rootContext()->setContextProperty(QStringLiteral("kbController"), &controller);
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setSource(QUrl(QStringLiteral("qrc:/preview/preview.qml")));
    view.resize(screen);
    view.setTitle(QStringLiteral("YumiBoard – preview"));
    QObject::connect(&view, &QQuickView::widthChanged, [&] {
        controller.setScreen(view.size(), view.width() > view.height());
    });
    QObject::connect(&view, &QQuickView::heightChanged, [&] {
        controller.setScreen(view.size(), view.width() > view.height());
    });
    view.show();

    QObject::connect(view.engine(), &QQmlEngine::quit, &app, &QGuiApplication::quit);
    QObject::connect(&controller, &KeyboardController::suggestionsChanged, [&] {
        QStringList s;
        for (const auto &i : controller.suggestions())
            s << (i.highlight ? QStringLiteral("[") + i.text + QStringLiteral("]") : i.text);
        sink.setStatus(s.join(QStringLiteral(" | ")));
    });

    // Scripted input once the language and engine are ready.
    const QString typeText = p.value(typeOpt);
    const QStringList swipes = p.values(swipeOpt);
    const QString shot = p.value(shotOpt);
    // Taps are spaced out like real typing so predictions arrive in between.
    auto tapChar = [&controller](QChar ch) {
        const Layer &layer = controller.layer();
        for (const auto &row : layer.rows)
            for (const Key &k : row) {
                if (ch == QLatin1Char(' ') ? k.action == KeyAction::Space
                                           : (k.action == KeyAction::Char && k.text == QString(ch).toLower())) {
                    controller.keyActivated(k);
                    return;
                }
            }
    };
    QTimer::singleShot(400, [&] {
        for (int i = 0; i < typeText.size(); ++i)
            QTimer::singleShot(40 * i, [tapChar, ch = typeText.at(i)] { tapChar(ch); });
        // Give each scripted swipe time to come back from the engine thread.
        int delay = 100 + 40 * typeText.size();
        for (const QString &w : swipes) {
            QTimer::singleShot(delay, [&controller, w] {
                SwipeKeyMap map;
                QVector<QPointF> path;
                const Layer &layer = controller.layer();
                for (const QChar ch : w) {
                    // Letters without their own key (ö on QWERTZ) are swiped through the base key.
                    const Key *k = findKey(layer, QString(ch));
                    if (!k && foldChar(ch.unicode()))
                        k = findKey(layer, QString(QChar(foldChar(ch.unicode()))));
                    if (!k)
                        k = findPopupOwner(layer, QString(ch).toLower());
                    if (k)
                        path << k->rect.center();
                }
                QVector<QPointF> dense;
                for (int i = 0; i + 1 < path.size(); ++i)
                    for (int s = 0; s < 8; ++s)
                        dense << path[i] + (path[i + 1] - path[i]) * (s / 8.0);
                if (!path.isEmpty())
                    dense << path.last();
                controller.swipeFinished(dense);
            });
            delay += 250;
        }
        if (p.isSet(layerOpt)) {
            for (const auto &row : controller.layer().rows)
                for (const Key &k : row)
                    if (k.action == KeyAction::Symbols) {
                        controller.keyActivated(k);
                        break;
                    }
        }
        if (!shot.isEmpty()) {
            QTimer::singleShot(delay + 400, [&] {
                if (p.isSet(popupOpt)) {
                    // Simulate a long press on the given key for the screenshot.
                    auto *item = view.rootObject()->findChild<QQuickItem *>(QStringLiteral("keyboard"));
                    if (const Key *k = findKey(controller.layer(), p.value(popupOpt))) {
                        const QPointF pos = item->mapToScene(k->rect.center());
                        QMouseEvent press(QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                        QCoreApplication::sendEvent(&view, &press);
                    }
                }
                QTimer::singleShot(p.isSet(popupOpt) ? 700 : 50, [&] {
                    view.grabWindow().save(shot);
                    QTextStream(stdout) << "text: " << sink.text() << "\nsuggestions: " << sink.status() << "\n";
                    app.quit();
                });
            });
        }
    });
    return app.exec();
}

#include "main.moc"
