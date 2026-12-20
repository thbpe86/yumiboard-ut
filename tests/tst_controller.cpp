// End-to-end behaviour of the keyboard controller with a fake text field:
// typing, autocaps, autocorrect + undo, swipe spacing, the optional keys.

#include "keyboard/keyboardcontroller.h"
#include "keyboard/textsink.h"
#include "paths.h"
#include "settings.h"
#include "testutil.h"

#include <QGuiApplication>
#include <QtTest>
#include <QSignalSpy>

class FakeField : public TextSink
{
public:
    QString text;
    QString preedit;
    int cursor = 0;

    void commitText(const QString &t, int replaceStart, int replaceLength) override
    {
        preedit.clear();
        if (replaceLength > 0) {
            const int start = qBound(0, cursor + replaceStart, text.size());
            text.remove(start, replaceLength);
            cursor = start;
        }
        text.insert(cursor, t);
        cursor += t.size();
    }
    void setPreedit(const QString &t) override { preedit = t; }
    void sendKey(Qt::Key key, Qt::KeyboardModifiers mods) override
    {
        if (key == Qt::Key_Backspace && cursor > 0) {
            int n = 1;
            if (mods & Qt::ControlModifier) {
                int i = cursor;
                while (i > 0 && text.at(i - 1).isSpace()) --i;
                while (i > 0 && !text.at(i - 1).isSpace()) --i;
                n = cursor - i;
            }
            text.remove(cursor - n, n);
            cursor -= n;
        } else if (key == Qt::Key_Return) {
            commitText(QStringLiteral("\n"), 0, 0);
        } else if (key == Qt::Key_Tab) {
            commitText(QStringLiteral("\t"), 0, 0);
        } else if (key == Qt::Key_Left) {
            cursor = qMax(0, cursor - 1);
        }
    }
    bool surroundingText(QString *t, int *c) override
    {
        *t = text;
        *c = cursor;
        return true;
    }
    void hideKeyboard() override {}
    QString all() const { return text + preedit; }
};

class TestController : public QObject
{
    Q_OBJECT
    TestEnvironment m_env;
    Settings *m_settings = nullptr;
    KeyboardController *m_c = nullptr;
    FakeField m_field;

    const Key *key(KeyAction a, const QString &text = QString()) const
    {
        for (const auto &row : m_c->layer().rows)
            for (const Key &k : row)
                if (k.action == a && (text.isEmpty() || k.text == text))
                    return &k;
        return nullptr;
    }

    // Tap each character, letting the engine thread answer in between.
    void type(const QString &s)
    {
        for (const QChar ch : s) {
            const Key *k = ch == QLatin1Char(' ') ? key(KeyAction::Space)
                                                  : key(KeyAction::Char, QString(ch).toLower());
            QVERIFY2(k, qPrintable(QString(ch)));
            m_c->keyActivated(*k);
            QTest::qWait(15);
        }
    }

    void swipe(const QString &word)
    {
        QVector<QPointF> path;
        for (const QChar ch : word)
            path << key(KeyAction::Char, QString(ch))->rect.center();
        QVector<QPointF> dense;
        for (int i = 0; i + 1 < path.size(); ++i)
            for (int s = 0; s < 10; ++s)
                dense << path[i] + (path[i + 1] - path[i]) * (s / 10.0);
        dense << path.last();
        const QString before = m_field.text;
        m_c->swipeFinished(dense);
        QTRY_VERIFY_WITH_TIMEOUT(m_field.text != before, 3000);
    }

private Q_SLOTS:
    void init()
    {
        QFile::remove(m_env.config.filePath(QStringLiteral("settings.ini")));
        m_settings = new Settings(nullptr, false);
        m_c = new KeyboardController(m_settings, nullptr);
        m_field = FakeField();
        m_c->setSink(&m_field);
        m_c->setKeyArea(QRectF(0, 0, 400, 260));
        m_c->setEditorState(EditorState());
        QTest::qWait(150); // dictionary load on the engine thread
    }

    void cleanup()
    {
        delete m_c;
        delete m_settings;
    }

    void autoCapsAndDoubleSpace()
    {
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Once);
        type(QStringLiteral("hello  there"));
        m_c->finishComposing();
        QCOMPARE(m_field.text, QStringLiteral("Hello. There"));
    }

    void autocorrectAndUndo()
    {
        type(QStringLiteral("i like teh "));
        QCOMPARE(m_field.text, QStringLiteral("I like the "));
        m_c->keyActivated(*key(KeyAction::Backspace));
        QCOMPARE(m_field.text, QStringLiteral("I like teh "));
    }

    void suggestionPick()
    {
        type(QStringLiteral("keyb"));
        QTRY_VERIFY_WITH_TIMEOUT(m_c->suggestions().size() > 1, 2000);
        int idx = -1;
        for (int i = 0; i < m_c->suggestions().size(); ++i)
            if (m_c->suggestions()[i].commit.compare(QLatin1String("keyboard"), Qt::CaseInsensitive) == 0)
                idx = i;
        QVERIFY(idx >= 0);
        m_c->suggestionActivated(idx);
        QCOMPARE(m_field.text, QStringLiteral("Keyboard "));
        // Punctuation after a picked word attaches to it.
        m_c->keyActivated(*key(KeyAction::Char, QStringLiteral(".")));
        QCOMPARE(m_field.text, QStringLiteral("Keyboard. "));
    }

    void swipeInsertsSpacesAndDeletesWholeWord()
    {
        swipe(QStringLiteral("hello"));
        QCOMPARE(m_field.text, QStringLiteral("Hello"));
        swipe(QStringLiteral("world"));
        QCOMPARE(m_field.text, QStringLiteral("Hello world"));
        m_c->keyActivated(*key(KeyAction::Backspace));
        QCOMPARE(m_field.text, QStringLiteral("Hello "));
        type(QStringLiteral("x"));
        m_c->finishComposing();
        QCOMPARE(m_field.text, QStringLiteral("Hello x"));
    }

    void optionalKeysFollowSettings()
    {
        QVERIFY(!key(KeyAction::Tab)); // off by default
        m_settings->set(SettingKey::TabKey, true);
        QVERIFY(key(KeyAction::Tab));
        QVERIFY(key(KeyAction::Enter));
        QVERIFY(key(KeyAction::Symbols));
        QCOMPARE(m_c->layer().rows.size(), 5);
        m_settings->set(SettingKey::TabKey, false);
        m_settings->set(SettingKey::EnterKey, false);
        m_settings->set(SettingKey::SymbolsKey, false);
        m_settings->set(SettingKey::NumberRow, false);
        QVERIFY(!key(KeyAction::Tab));
        QVERIFY(!key(KeyAction::Enter));
        QVERIFY(!key(KeyAction::Symbols));
        QCOMPARE(m_c->layer().rows.size(), 4);
        // Long-press symbols still work.
        const Key *a = key(KeyAction::Char, QStringLiteral("a"));
        m_c->keyActivated(*a, a->popup.first());
        QCOMPARE(m_field.all(), QStringLiteral("@"));
    }

    void passwordFieldsDisablePrediction()
    {
        EditorState s;
        s.contentType = ContentType::Password;
        s.hiddenText = true;
        m_c->setEditorState(s);
        QVERIFY(!m_c->swipeEnabled());
        type(QStringLiteral("teh "));
        QCOMPARE(m_field.text, QStringLiteral("teh "));
        QVERIFY(m_field.preedit.isEmpty());
    }

    void unchangedEditorStateKeepsLayer()
    {
        // Maliit re-sends the editor state after every edit; rebuilding the
        // layer then would cancel held keys (backspace repeat, rollover).
        QSignalSpy spy(m_c, &KeyboardController::layerChanged);
        m_c->setEditorState(EditorState());
        type(QStringLiteral("ab"));
        m_c->setEditorState(EditorState());
        QCOMPARE(spy.count(), 0);
        EditorState s;
        s.contentType = ContentType::Email;
        m_c->setEditorState(s);
        QCOMPARE(spy.count(), 1);
    }

    // maliit re-sends an unchanged editor state after many events; that must
    // not undo a Shift the user just pressed (or released).
    void manualShiftSurvivesEditorUpdates()
    {
        type(QStringLiteral("hello "));
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Off); // mid-sentence
        m_c->keyActivated(*key(KeyAction::Shift));
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Once);
        m_c->setEditorState(EditorState());
        m_c->editorTextChanged();
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Once);
        type(QStringLiteral("w"));
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Off);
        m_c->finishComposing();
        QCOMPARE(m_field.text, QStringLiteral("Hello W"));

        // At a sentence start auto-caps turns Shift on; turning it off sticks.
        type(QStringLiteral(". "));
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Once);
        QTest::qWait(400); // not a double tap
        m_c->keyActivated(*key(KeyAction::Shift));
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Off);
        m_c->setEditorState(EditorState());
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Off);
    }

    void numberFieldsUseNumberPad()
    {
        m_c->setScreen(QSize(1080, 2290), false);
        const QSizeF letters = m_c->keyboardSize();
        QSignalSpy sized(m_c, &KeyboardController::sizeChanged);
        EditorState s;
        s.contentType = ContentType::Number;
        m_c->setEditorState(s);
        QCOMPARE(m_c->layer().id, LayerId::Number);
        // 4 rows of letter-row height + 20%: still shorter than the letters.
        QVERIFY(m_c->isCompactPad());
        QCOMPARE(sized.count(), 1);
        QVERIFY(m_c->keyboardSize().height() < letters.height());
        QCOMPARE(m_c->keyboardSize().width(), letters.width());
        QVERIFY(!m_c->isFloatingPad()); // a phone in portrait: full width
        m_c->setEditorState(EditorState());
        QCOMPARE(m_c->keyboardSize(), letters);
    }

    // Convergence: on a large screen the number pad floats as a card of
    // sensible size instead of stretching across the width.
    void numberPadFloatsOnLargeScreens()
    {
        const qreal pxPerMm = 3.78; // 96 dpi monitor
        m_c->setScreen(QSize(1920, 1080), true, pxPerMm);
        EditorState s;
        s.contentType = ContentType::Number;
        m_c->setEditorState(s);
        QVERIFY(m_c->isFloatingPad());
        const QSizeF pad = m_c->keyboardSize();
        QVERIFY(pad.width() < 1920 * 0.5);
        // 4 rows of at most 13 mm, plus the card's inset.
        QVERIFY(pad.height() <= 4 * 13 * pxPerMm + 2 * KeyboardController::floatingInset() + 0.01);
        QVERIFY(pad.width() > pad.height()); // keys wider than tall
        m_c->setEditorState(EditorState());
        QVERIFY(!m_c->isFloatingPad());
    }

    void landscapeHidesNumberRow()
    {
        QVERIFY(m_settings->boolValue(SettingKey::NumberRow));
        m_c->setScreen(QSize(400, 800), false);
        const int portraitRows = m_c->layer().rows.size();
        m_c->setScreen(QSize(800, 400), true);
        QCOMPARE(int(m_c->layer().rows.size()), portraitRows - 1);
        m_c->setScreen(QSize(400, 800), false);
        QCOMPARE(int(m_c->layer().rows.size()), portraitRows);
        // Portrait still follows the setting.
        m_settings->set(SettingKey::NumberRow, false);
        QCOMPARE(int(m_c->layer().rows.size()), portraitRows - 1);
    }

    void bottomPaddingAddsHeight()
    {
        QCOMPARE(m_settings->realValue(SettingKey::BottomPadding), 20.0); // default
        m_settings->set(SettingKey::BottomPadding, 0);
        m_c->setScreen(QSize(400, 800), false);
        const QSizeF before = m_c->keyboardSize();
        m_settings->set(SettingKey::BottomPadding, 20);
        QCOMPARE(m_c->bottomPadding(), Paths::dp(20));
        QCOMPARE(m_c->keyboardSize().height(), before.height() + Paths::dp(20));
        QCOMPARE(m_c->keyboardSize().width(), before.width());
        // A full-width number pad keeps its key rows and grows by the padding.
        EditorState s;
        s.contentType = ContentType::Number;
        m_settings->set(SettingKey::BottomPadding, 0);
        m_c->setEditorState(s);
        const qreal padBefore = m_c->keyboardSize().height();
        m_settings->set(SettingKey::BottomPadding, 20);
        QCOMPARE(m_c->keyboardSize().height(), padBefore + Paths::dp(20));
        m_c->setEditorState(EditorState());
    }

    void shiftStates()
    {
        m_c->setEditorState(EditorState());
        type(QStringLiteral("a"));
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Off);
        const Key *shift = key(KeyAction::Shift);
        m_c->keyActivated(*shift);
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Once);
        m_c->keyActivated(*shift); // quick double tap = caps lock
        QCOMPARE(m_c->shift(), KeyboardController::Shift::Locked);
        type(QStringLiteral("bc"));
        m_c->finishComposing();
        QCOMPARE(m_field.text, QStringLiteral("ABC"));
    }

    void resizeIsClamped()
    {
        m_c->setScreen(QSize(400, 800), false);
        m_c->resizeBy(1.0, 0, false);
        QCOMPARE(m_settings->realValue(SettingKey::HeightPortrait), 0.75);
        m_c->resizeBy(0, -1.0, false);
        QCOMPARE(m_settings->realValue(SettingKey::WidthPortrait), 0.4);
        QCOMPARE(m_c->keyboardSize(), QSizeF(160, 600 + m_c->bottomPadding()));
    }

    // "Suggestion bar" off hides the bar even while swipe typing is on.
    void suggestionBarFollowsSetting()
    {
        QVERIFY(m_c->swipeEnabled());
        QVERIFY(m_c->suggestionBarVisible());
        m_settings->set(SettingKey::Suggestions, false);
        QVERIFY(m_c->swipeEnabled());
        QVERIFY(!m_c->suggestionBarVisible());
        m_settings->set(SettingKey::Suggestions, true);
        QVERIFY(m_c->suggestionBarVisible());
    }

    // The settings app's preview shares the app's Settings and follows every
    // change: suggestion bar, suggestion count, autocorrect and keys.
    void previewFollowsSharedSettings()
    {
        KeyboardController preview(m_settings, nullptr, nullptr, false);
        preview.setPreview(true);
        preview.setKeyArea(QRectF(0, 0, 400, 260));
        QVERIFY(preview.suggestionBarVisible());
        QCOMPARE(preview.suggestions().size(), 3);
        QVERIFY(preview.suggestions()[1].highlight);

        m_settings->set(SettingKey::SuggestionCount, 5);
        QCOMPARE(preview.suggestions().size(), 5);
        m_settings->set(SettingKey::Autocorrect, 0);
        for (const SuggestionItem &s : preview.suggestions())
            QVERIFY(!s.highlight);
        m_settings->set(SettingKey::Suggestions, false);
        QVERIFY(!preview.suggestionBarVisible());
        QVERIFY(preview.suggestions().isEmpty());

        const int rows = preview.layer().rows.size();
        m_settings->set(SettingKey::NumberRow, false);
        QCOMPARE(preview.layer().rows.size(), rows - 1);
    }
};

QTEST_MAIN(TestController)
#include "tst_controller.moc"
