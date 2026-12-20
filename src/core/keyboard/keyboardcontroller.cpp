#include "keyboardcontroller.h"
#include "feedback.h"
#include "keyboard/textsink.h"
#include "paths.h"
#include "settings.h"
#include "theme/themestore.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

namespace {

bool isSentenceEnd(QChar c)
{
    return c == QLatin1Char('.') || c == QLatin1Char('!') || c == QLatin1Char('?') || c == QChar(0x2026);
}

// Punctuation that attaches to the previous word ("word." not "word .").
bool attachesLeft(const QString &s)
{
    static const QString set = QStringLiteral(".,!?;:)]}…%");
    return s.size() == 1 && set.contains(s.at(0));
}

bool isWordText(const QString &s, bool composing)
{
    if (s.isEmpty())
        return false;
    const QChar c = s.at(0);
    if (c.isLetterOrNumber() || c.isMark())
        return true;
    // Apostrophes and hyphens continue a word that is being typed.
    if (composing && (c == QLatin1Char('\'') || c == QChar(0x2019) || c == QLatin1Char('-')))
        return true;
    return false;
}

} // namespace

KeyboardController::KeyboardController(Settings *settings, ThemeStore *themes, QObject *parent, bool withEngine)
    : QObject(parent)
    , m_settings(settings)
    , m_themes(themes)
{
    if (!m_settings) {
        m_settings = new Settings(this, false);
        m_ownsSettings = true;
    }
    if (!m_themes)
        m_themes = new ThemeStore(this, true);
    if (withEngine) {
        m_engine = new EngineHost(this);
        connect(m_engine, &EngineHost::predicted, this, &KeyboardController::onPredicted);
        connect(m_engine, &EngineHost::swipeDecoded, this, &KeyboardController::onSwipeDecoded);
    }
    connect(m_settings, &Settings::valueChanged, this, &KeyboardController::onSettingChanged);
    connect(m_themes, &ThemeStore::changed, this, &KeyboardController::loadTheme);

    m_resizeSaveTimer.setSingleShot(true);
    m_resizeSaveTimer.setInterval(350);
    connect(&m_resizeSaveTimer, &QTimer::timeout, this, [this] {
        // Values were already stored with set() during the drag; this only
        // exists to batch file writes.
        m_resizeDirty = false;
    });

    loadTheme();
    loadLanguage(m_settings->stringValue(SettingKey::ActiveLanguage));
}

KeyboardController::~KeyboardController() = default;

void KeyboardController::setFeedback(Feedback *f)
{
    m_feedback = f;
    if (m_feedback) {
        m_feedback->setSoundEnabled(m_settings->boolValue(SettingKey::Sound));
        m_feedback->setHapticsEnabled(m_settings->boolValue(SettingKey::Haptics));
    }
}

// ---------------------------------------------------------------------------
// settings / theme / language

void KeyboardController::onSettingChanged(const QString &key)
{
    if (key.startsWith(QLatin1String("theme/"))) {
        loadTheme();
    } else if (key == SettingKey::ActiveLanguage || key == SettingKey::Languages) {
        QString lang = m_settings->stringValue(SettingKey::ActiveLanguage);
        const QStringList enabled = m_settings->languages();
        if (!enabled.contains(lang))
            lang = enabled.first();
        if (lang != m_language)
            loadLanguage(lang);
        else
            rebuildLayer(); // globe key may have appeared/disappeared
    } else if (key == SettingKey::LanguageLayouts) {
        if (chosenLayout() != m_layoutId)
            loadLanguage(m_language);
    } else if (key.startsWith(QLatin1String("layout/height")) || key.startsWith(QLatin1String("layout/width"))
               || key == SettingKey::Alignment || key == SettingKey::BottomPadding) {
        Q_EMIT sizeChanged();
    } else if (key.startsWith(QLatin1String("layout/"))) {
        rebuildLayer();
    } else if (key == SettingKey::Sound || key == SettingKey::Haptics) {
        setFeedback(m_feedback);
    } else if (key.startsWith(QLatin1String("typing/"))) {
        clearSuggestions(); // in preview mode: refreshes the sample words
        rebuildLayer();
    }
}

void KeyboardController::setPreview(bool on)
{
    if (on == m_preview)
        return;
    m_preview = on;
    clearSuggestions(); // in preview mode: the sample words
    rebuildLayer(); // the suggestion bar may appear or disappear
}

void KeyboardController::showPreviewSuggestions()
{
    QVector<SuggestionItem> items;
    if (!m_settings->boolValue(SettingKey::Suggestions)) {
        if (!m_suggestions.isEmpty()) {
            m_suggestions.clear();
            Q_EMIT suggestionsChanged();
        }
        return;
    }
    static const char *const words[] = {"the", "and", "you", "with", "for"};
    const int count = qBound(1, m_settings->intValue(SettingKey::SuggestionCount), 5);
    for (int i = 0; i < count; ++i) {
        const QString w = QString::fromLatin1(words[i]);
        items.append({w, w, false});
    }
    // The auto-correct pick is shown in bold, in the middle when there are 3.
    if (m_settings->intValue(SettingKey::Autocorrect) > 0)
        items[count >= 3 ? 1 : 0].highlight = true;
    m_suggestions = items;
    m_suggestionsAreSwipe = false;
    Q_EMIT suggestionsChanged();
}

void KeyboardController::setThemeOverride(const Theme &t)
{
    m_themeOverride = true;
    m_theme = t;
    Q_EMIT themeChanged();
}

void KeyboardController::clearThemeOverride()
{
    m_themeOverride = false;
    loadTheme();
}

void KeyboardController::lockShift()
{
    if (m_layerId == LayerId::Letters)
        setShift(Shift::Locked);
}

void KeyboardController::loadTheme()
{
    if (m_themeOverride)
        return;
    QString id = m_settings->stringValue(SettingKey::Theme);
    if (m_settings->boolValue(SettingKey::FollowSystemTheme) && ThemeStore::systemPrefersDark())
        id = m_settings->stringValue(SettingKey::DarkTheme);
    m_theme = m_themes->theme(id);
    Q_EMIT themeChanged();
}

void KeyboardController::loadLanguage(const QString &id0)
{
    QString id = id0.isEmpty() ? QStringLiteral("en_US") : id0;
    m_pack = PackRegistry::find(id);
    if (!m_pack.isValid() && id != QLatin1String("en_US")) {
        id = QStringLiteral("en_US");
        m_pack = PackRegistry::find(id);
    }
    m_language = id;
    m_layoutId = chosenLayout();
    QString error;
    if (!m_pack.isValid() || !m_letters.load(m_pack.layoutFile(m_layoutId), &error))
        m_letters = LetterLayout::fallback();
    if (m_engine) {
        m_engine->loadLanguage(id, m_pack.dictionary,
                               Paths::userDictDir() + QLatin1Char('/') + id + QStringLiteral(".txt"));
    }
    reset();
    rebuildLayer();
}

QString KeyboardController::chosenLayout() const
{
    const QString wanted = m_settings->layoutFor(m_language);
    for (const PackLayoutInfo &l : m_pack.layouts) {
        if (l.id == wanted)
            return wanted;
    }
    return m_pack.defaultLayout;
}

void KeyboardController::rebuildLayer()
{
    const QSizeF sizeBefore = keyboardSize();
    LayoutOptions o;
    o.numberRow = numberRowShown();
    o.tabKey = m_settings->boolValue(SettingKey::TabKey);
    o.enterKey = m_settings->boolValue(SettingKey::EnterKey);
    o.symbolsKey = m_settings->boolValue(SettingKey::SymbolsKey);
    o.keyHints = m_settings->boolValue(SettingKey::KeyHints);
    o.globeKey = m_settings->languages().size() > 1;
    o.contentType = m_editor.contentType;
    m_layer = LayoutBuilder::build(m_letters, m_layerId, o);

    if (m_keyArea.isValid()) {
        LayoutBuilder::place(m_layer, m_keyArea);
        if (m_engine) {
            // The swipe/proximity key map always comes from the letters layer.
            Layer letters = m_layerId == LayerId::Letters ? m_layer
                                                           : LayoutBuilder::build(m_letters, LayerId::Letters, o);
            if (m_layerId != LayerId::Letters)
                LayoutBuilder::place(letters, m_keyArea);
            SwipeKeyMap map;
            for (const auto &row : letters.rows) {
                for (const Key &k : row) {
                    if (!k.isLetter)
                        continue;
                    const int idx = map.centers.size();
                    map.centers.append(k.rect.center());
                    if (map.keySize.isEmpty())
                        map.keySize = k.rect.size();
                    const QVector<quint32> cps = codePoints(k.text);
                    if (cps.size() == 1)
                        map.add(cps.first(), idx);
                }
            }
            // Accented variants from the popups map to their base key unless
            // they have a key of their own (added above, so never overridden).
            int idx = 0;
            for (const auto &row : letters.rows) {
                for (const Key &k : row) {
                    if (!k.isLetter)
                        continue;
                    for (const QString &p : k.popup) {
                        const QVector<quint32> cps = codePoints(p);
                        if (cps.size() == 1)
                            map.add(cps.first(), idx);
                    }
                    ++idx;
                }
            }
            m_engine->setKeyMap(map);
        }
    }
    Q_EMIT layerChanged();
    if (keyboardSize() != sizeBefore)
        Q_EMIT sizeChanged(); // entering or leaving a number/phone pad
}

void KeyboardController::setKeyArea(const QRectF &area)
{
    if (area == m_keyArea)
        return;
    m_keyArea = area;
    rebuildLayer();
}

void KeyboardController::setLayerId(LayerId id)
{
    if (id == m_layerId)
        return;
    m_layerId = id;
    rebuildLayer();
}

void KeyboardController::setShift(Shift s)
{
    if (s == m_shift)
        return;
    m_shift = s;
    Q_EMIT shiftChanged();
}

// ---------------------------------------------------------------------------
// feature switches

bool KeyboardController::predictionActive() const
{
    if (!m_engine || !m_settings->boolValue(SettingKey::Suggestions))
        return false;
    if (!m_editor.predictionAllowed || m_editor.hiddenText)
        return false;
    switch (m_editor.contentType) {
    case ContentType::Password:
    case ContentType::Number:
    case ContentType::Phone:
        return false;
    default:
        return true;
    }
}

bool KeyboardController::autocorrectActive() const
{
    return predictionActive() && m_editor.correctionAllowed
        && m_editor.contentType == ContentType::Text
        && m_settings->intValue(SettingKey::Autocorrect) > 0;
}

bool KeyboardController::autoCapsActive() const
{
    return m_settings->boolValue(SettingKey::AutoCaps) && m_editor.autoCapsAllowed
        && m_editor.contentType == ContentType::Text && !m_editor.hiddenText;
}

bool KeyboardController::swipeEnabled() const
{
    return m_engine && m_settings->boolValue(SettingKey::Swipe) && m_layerId == LayerId::Letters
        && m_editor.contentType == ContentType::Text && !m_editor.hiddenText;
}

bool KeyboardController::swipeTrailEnabled() const
{
    return m_settings->boolValue(SettingKey::SwipeTrail);
}

bool KeyboardController::keyPreviewEnabled() const
{
    return m_settings->boolValue(SettingKey::KeyPreview);
}

bool KeyboardController::backspaceWordsEnabled() const
{
    return m_settings->boolValue(SettingKey::BackspaceWords);
}

int KeyboardController::longPressMs() const
{
    return qBound(150, m_settings->intValue(SettingKey::LongPressMs), 1000);
}

bool KeyboardController::suggestionBarVisible() const
{
    // Off means off, also while swiping: a swiped word is still committed,
    // only the alternatives are not offered.
    if (!m_settings->boolValue(SettingKey::Suggestions))
        return false;
    if (m_preview)
        return true;
    return predictionActive() || swipeEnabled();
}

QString KeyboardController::spaceLabel() const
{
    if (m_settings->languages().size() < 2)
        return QString();
    return m_pack.nativeName.isEmpty() ? m_language : m_pack.nativeName;
}

QString KeyboardController::alignment() const
{
    return m_settings->stringValue(SettingKey::Alignment);
}

qreal KeyboardController::suggestionBarHeight(qreal keyboardHeight)
{
    return qBound(Paths::dp(30), keyboardHeight * 0.13, Paths::dp(46));
}

bool KeyboardController::isCompactPad() const
{
    return m_layer.id == LayerId::Number || m_layer.id == LayerId::Phone;
}

QSizeF KeyboardController::keyboardSize() const
{
    if (isCompactPad() && !m_layer.rows.isEmpty())
        return padGeometry().size;
    return fullKeyboardSize();
}

QSizeF KeyboardController::fullKeyboardSize() const
{
    const qreal h = m_settings->realValue(m_landscape ? SettingKey::HeightLandscape : SettingKey::HeightPortrait);
    const qreal w = m_settings->realValue(m_landscape ? SettingKey::WidthLandscape : SettingKey::WidthPortrait);
    return QSizeF(m_screen.width() * qBound(0.4, w, 1.0),
                  m_screen.height() * qBound(0.15, h, 0.75) + bottomPadding());
}

qreal KeyboardController::bottomPadding() const
{
    return Paths::dp(qBound(0.0, m_settings->realValue(SettingKey::BottomPadding), 60.0));
}

bool KeyboardController::numberRowShown() const
{
    // Landscape has little height to spare: letters get it instead.
    return m_settings->boolValue(SettingKey::NumberRow) && !m_landscape;
}

KeyboardController::PadGeometry KeyboardController::padGeometry() const
{
    const QSizeF full = fullKeyboardSize();
    // Rows as tall as the letter keyboard's: letter rows + number row +
    // bottom row share what the suggestion bar leaves.
    const int letterRows = qMax(3, int((m_letters.rows().isEmpty() ? LetterLayout::fallback() : m_letters).rows().size()))
        + (numberRowShown() ? 1 : 0) + 1;
    const qreal padding = Paths::dp(6); // keyAreaRect's top + bottom padding
    // Pads get 20% taller rows than letters: digits (PIN codes) are typed
    // with less context, so bigger targets help.
    const qreal bottom = bottomPadding();
    const qreal keysH = full.height() - bottom; // the letter keyboard without the corner padding
    qreal rowH = 1.2 * (keysH - suggestionBarHeight(keysH) - padding) / letterRows;
    // On a large screen that would give huge keys: no taller than a
    // fingertip-sized key (a phone in portrait stays below this).
    if (m_pxPerMm > 0)
        rowH = qMin(rowH, 13.0 * m_pxPerMm);
    int cols = 1;
    for (const auto &row : m_layer.rows)
        cols = qMax(cols, int(row.size()));
    PadGeometry g;
    // Keys about 1.6 times as wide as tall.
    const qreal width = cols * rowH * 1.6 + 2 * floatingInset();
    g.floating = width < full.width() * 0.85;
    // A floating card is lifted by the padding instead (see the plugin).
    const qreal inner = g.floating ? 2 * floatingInset() : padding + bottom;
    const qreal height = qMin(full.height(), m_layer.rows.size() * rowH + inner);
    g.size = QSizeF(g.floating ? width : full.width(), height);
    return g;
}

bool KeyboardController::isFloatingPad() const
{
    return isCompactPad() && !m_layer.rows.isEmpty() && padGeometry().floating;
}

qreal KeyboardController::floatingMargin()
{
    return Paths::dp(12);
}

qreal KeyboardController::floatingRadius()
{
    return Paths::dp(14);
}

qreal KeyboardController::floatingInset()
{
    return Paths::dp(8);
}

void KeyboardController::setScreen(const QSize &size, bool landscape, qreal pxPerMm)
{
    if (size == m_screen && landscape == m_landscape && qFuzzyCompare(pxPerMm + 1, m_pxPerMm + 1))
        return;
    const bool turned = landscape != m_landscape;
    m_screen = size;
    m_landscape = landscape;
    m_pxPerMm = pxPerMm;
    if (turned)
        rebuildLayer(); // the number row follows the orientation
    Q_EMIT sizeChanged();
}

void KeyboardController::setLandscape(bool landscape)
{
    setScreen(m_screen, landscape, m_pxPerMm);
}

void KeyboardController::setResizeMode(bool on)
{
    if (on == m_resizeMode)
        return;
    m_resizeMode = on;
    Q_EMIT resizeModeChanged();
}

void KeyboardController::resizeBy(qreal dHeight, qreal dWidth, bool fromLeft)
{
    Q_UNUSED(fromLeft)
    const QString hk = m_landscape ? SettingKey::HeightLandscape : SettingKey::HeightPortrait;
    const QString wk = m_landscape ? SettingKey::WidthLandscape : SettingKey::WidthPortrait;
    if (!qFuzzyIsNull(dHeight))
        m_settings->set(hk, qBound(0.15, m_settings->realValue(hk) + dHeight, 0.75));
    if (!qFuzzyIsNull(dWidth))
        m_settings->set(wk, qBound(0.4, m_settings->realValue(wk) + dWidth, 1.0));
    m_resizeDirty = true;
    m_resizeSaveTimer.start();
}

// ---------------------------------------------------------------------------
// editor state

void KeyboardController::setEditorState(const EditorState &s)
{
    // Maliit reports the editor state after every text change. Rebuilding the
    // layer would cancel keys still held (backspace repeat, rollover typing),
    // so only do it when something that shapes the layer changed.
    if (s == m_editor) {
        updateAutoCaps(true);
        return;
    }
    const bool typeChanged = s.contentType != m_editor.contentType;
    m_editor = s;
    if (typeChanged || m_layerId == LayerId::Number || m_layerId == LayerId::Phone)
        m_layerId = LayoutBuilder::defaultLayer(s.contentType);
    rebuildLayer();
    updateAutoCaps();
}

void KeyboardController::reset()
{
    m_composing.clear();
    m_autocorrect.clear();
    m_undo.valid = false;
    m_autoSpace = false;
    m_swipeWordLen = 0;
    m_swipePendingSpace = false;
    m_swipeActive = false;
    m_swipeInFlight = false;
    m_finalSwipeSeq = -1;
    clearSuggestions();
}

void KeyboardController::finishComposing()
{
    if (!m_composing.isEmpty())
        commitComposing(false, QString());
    reset();
}

void KeyboardController::editorTextChanged()
{
    if (m_composing.isEmpty())
        updateAutoCaps(true);
}

QString KeyboardController::textBeforeCursor(int max) const
{
    if (!m_sink)
        return QString();
    QString text;
    int cursor = 0;
    if (!m_sink->surroundingText(&text, &cursor))
        return QString();
    cursor = qBound(0, cursor, text.size());
    const int start = qMax(0, cursor - max);
    return text.mid(start, cursor - start);
}

QString KeyboardController::previousWord() const
{
    const QString before = textBeforeCursor(64);
    if (before.isEmpty())
        return m_lastWord;
    static const QRegularExpression re(QStringLiteral("([\\w'’-]+)[^\\w]*$"),
                                       QRegularExpression::UseUnicodePropertiesOption);
    const auto m = re.match(before);
    return m.hasMatch() ? m.captured(1) : QString();
}

QString KeyboardController::autoCapsContext() const
{
    QString text;
    int cursor = 0;
    if (m_sink && m_sink->surroundingText(&text, &cursor)) {
        cursor = qBound(0, cursor, text.size());
        return QString::number(cursor) + QLatin1Char('|') + text.mid(qMax(0, cursor - 16), qMin(cursor, 16));
    }
    return QStringLiteral("w|") + m_lastWord;
}

void KeyboardController::updateAutoCaps(bool onlyOnChange)
{
    const QString context = autoCapsContext();
    if (onlyOnChange && context == m_autoCapsContext)
        return;
    m_autoCapsContext = context;
    if (m_shift == Shift::Locked || m_layerId != LayerId::Letters)
        return;
    if (!autoCapsActive() || !m_composing.isEmpty()) {
        if (!m_composing.isEmpty())
            return;
        setShift(Shift::Off);
        return;
    }
    QString text;
    int cursor = 0;
    bool cap = false;
    if (m_sink && m_sink->surroundingText(&text, &cursor)) {
        const QString before = text.left(qBound(0, cursor, text.size()));
        int i = before.size() - 1;
        if (i < 0) {
            cap = true;
        } else if (before.at(i) == QLatin1Char('\n')) {
            cap = true;
        } else if (before.at(i).isSpace()) {
            while (i >= 0 && before.at(i) == QLatin1Char(' '))
                --i;
            cap = i < 0 || isSentenceEnd(before.at(i)) || before.at(i) == QLatin1Char('\n');
        }
    } else {
        cap = m_lastWord.isEmpty();
    }
    setShift(cap ? Shift::Once : Shift::Off);
}

QString KeyboardController::caseFor(const QString &word) const
{
    if (m_shift == Shift::Locked)
        return QLocale(m_language).toUpper(word);
    if (m_shift == Shift::Once && !word.isEmpty())
        return QLocale(m_language).toUpper(word.left(1)) + word.mid(1);
    return word;
}

// ---------------------------------------------------------------------------
// key handling

void KeyboardController::keyDown(const Key &key)
{
    Q_UNUSED(key)
    if (m_feedback)
        m_feedback->keyPress();
}

void KeyboardController::keyActivated(const Key &key, const QString &popupText)
{
    if (!m_sink && key.action == KeyAction::Char)
        return;

    if (PopupAction::isAction(popupText)) {
        if (popupText == PopupAction::Settings) {
            if (m_sink)
                m_sink->openSettings();
        } else if (popupText == PopupAction::Resize) {
            setResizeMode(!m_resizeMode);
        } else if (popupText == PopupAction::Hide) {
            hideKeyboard();
        }
        return;
    }

    switch (key.action) {
    case KeyAction::Char: {
        QString text = popupText.isEmpty() ? key.text : popupText;
        if (shifted())
            text = popupText.isEmpty() ? key.shiftedText(m_language) : QLocale(m_language).toUpper(popupText);
        insertText(text);
        break;
    }
    case KeyAction::Shift:
        if (m_shift == Shift::Locked) {
            setShift(Shift::Off);
        } else if (m_shift == Shift::Once && m_lastShiftTap.isValid() && m_lastShiftTap.elapsed() < 350) {
            setShift(Shift::Locked);
        } else {
            setShift(m_shift == Shift::Off ? Shift::Once : Shift::Off);
        }
        m_lastShiftTap.start();
        break;
    case KeyAction::Backspace:
        backspaceRepeat(1);
        break;
    case KeyAction::Enter:
        if (!m_sink)
            break;
        commitComposing(true, QString());
        m_undo.valid = false;
        m_swipePendingSpace = false;
        m_swipeWordLen = 0;
        m_autoSpace = false;
        m_sink->sendKey(Qt::Key_Return);
        updateAutoCaps();
        requestPredictions();
        break;
    case KeyAction::Space:
        if (m_sink)
            handleSeparator(QStringLiteral(" "));
        break;
    case KeyAction::Tab:
        if (!m_sink)
            break;
        commitComposing(false, QString());
        m_swipePendingSpace = false;
        m_swipeWordLen = 0;
        m_sink->sendKey(Qt::Key_Tab);
        break;
    case KeyAction::Symbols:
        setLayerId(LayerId::Symbols);
        break;
    case KeyAction::Symbols2:
        setLayerId(LayerId::Symbols2);
        break;
    case KeyAction::Letters:
        setLayerId(LayerId::Letters);
        updateAutoCaps();
        break;
    case KeyAction::Globe: {
        const QStringList langs = m_settings->languages();
        const int i = langs.indexOf(m_language);
        m_settings->set(SettingKey::ActiveLanguage, langs.value((i + 1) % langs.size()));
        break;
    }
    }
}

void KeyboardController::insertText(const QString &text)
{
    m_undo.valid = false;
    if (!isWordText(text, !m_composing.isEmpty())) {
        handleSeparator(text);
        return;
    }
    if (m_swipePendingSpace) {
        m_sink->commitText(QStringLiteral(" "));
        m_swipePendingSpace = false;
    }
    m_autoSpace = false;
    m_swipeWordLen = 0;
    if (predictionActive()) {
        m_composing += text;
        m_sink->setPreedit(m_composing);
        requestPredictions();
    } else {
        m_sink->commitText(text);
    }
    if (m_shift == Shift::Once)
        setShift(Shift::Off);
}

void KeyboardController::handleSeparator(const QString &sep)
{
    const bool space = sep == QLatin1String(" ");
    if (!m_composing.isEmpty()) {
        commitComposing(true, sep);
        m_lastSpace.invalidate();
        if (space)
            m_lastSpace.start();
    } else if (space) {
        const QString before = textBeforeCursor(3);
        const bool doublePeriod = m_settings->boolValue(SettingKey::DoubleSpacePeriod)
                                  && m_lastSpace.isValid() && m_lastSpace.elapsed() < 600
                                  && before.size() >= 2 && before.endsWith(QLatin1Char(' '))
                                  && before.at(before.size() - 2).isLetterOrNumber()
                                  && m_editor.contentType == ContentType::Text;
        if (doublePeriod) {
            m_sink->commitText(QStringLiteral(". "), -1, 1);
            m_lastSpace.invalidate();
        } else {
            m_sink->commitText(sep);
            m_lastSpace.start();
        }
        m_swipePendingSpace = false;
    } else if (m_autoSpace && attachesLeft(sep)) {
        // "word |" + "." -> "word. |"
        m_sink->commitText(sep + QLatin1Char(' '), -1, 1);
    } else {
        m_sink->commitText(sep);
        m_lastSpace.invalidate();
    }
    // After "word," a following swipe should get its own space.
    m_swipePendingSpace = !space && attachesLeft(sep) && m_swipeWordLen > 0;
    m_autoSpace = false;
    m_swipeWordLen = 0;
    if (m_shift == Shift::Once)
        setShift(Shift::Off);
    updateAutoCaps();
    requestPredictions();
}

void KeyboardController::commitComposing(bool applyAutocorrect, const QString &separator)
{
    if (!m_sink)
        return;
    if (m_composing.isEmpty()) {
        if (!separator.isEmpty())
            m_sink->commitText(separator);
        return;
    }
    const QString word = m_composing;
    QString out = word;
    if (applyAutocorrect && autocorrectActive() && !m_autocorrect.isEmpty() && m_autocorrect != word) {
        out = m_autocorrect;
        m_undo = {word, out, separator, true};
    } else if (m_engine && predictionActive() && m_settings->boolValue(SettingKey::LearnWords)) {
        m_engine->learn(word);
    }
    m_composing.clear();
    m_autocorrect.clear();
    m_sink->commitText(out + separator);
    m_lastWord = out;
}

void KeyboardController::backspaceRepeat(int count)
{
    if (!m_sink)
        return;
    for (int i = 0; i < count; ++i) {
        if (m_undo.valid) {
            // Undo the autocorrection we just made.
            const int len = m_undo.replacement.size() + m_undo.separator.size();
            m_sink->commitText(m_undo.original + m_undo.separator, -len, len);
            if (m_engine)
                m_engine->learn(m_undo.original, 2);
            m_undo.valid = false;
            continue;
        }
        if (!m_composing.isEmpty()) {
            const QVector<quint32> cps = codePoints(m_composing);
            m_composing.chop(QChar::requiresSurrogates(cps.last()) ? 2 : 1);
            m_sink->setPreedit(m_composing);
            continue;
        }
        if (m_swipeWordLen > 0) {
            // A swiped word is removed as a whole; the space before it stays.
            const int len = m_swipeWordLen - (m_swipeSpace ? 1 : 0);
            m_sink->commitText(QString(), -len, len);
            m_swipeWordLen = 0;
            m_swipePendingSpace = false;
            continue;
        }
        m_autoSpace = false;
        m_swipePendingSpace = false;
        m_sink->sendKey(Qt::Key_Backspace);
    }
    if (m_composing.isEmpty()) {
        m_autocorrect.clear();
        updateAutoCaps();
    }
    requestPredictions();
}

void KeyboardController::deleteWordsBackward(int n)
{
    if (!m_sink || n <= 0)
        return;
    if (!m_composing.isEmpty()) {
        m_composing.clear();
        m_sink->setPreedit(QString());
        --n;
    }
    for (int i = 0; i < n; ++i)
        m_sink->sendKey(Qt::Key_Backspace, Qt::ControlModifier);
    m_swipeWordLen = 0;
    m_swipePendingSpace = false;
    m_undo.valid = false;
    updateAutoCaps();
    requestPredictions();
}

void KeyboardController::hideKeyboard()
{
    if (m_sink)
        m_sink->hideKeyboard();
    Q_EMIT keyboardHideRequested();
}

void KeyboardController::moveCursor(int steps)
{
    if (!m_sink || steps == 0)
        return;
    if (!m_composing.isEmpty())
        commitComposing(false, QString());
    m_swipeWordLen = 0;
    m_swipePendingSpace = false;
    m_autoSpace = false;
    m_undo.valid = false;
    const Qt::Key k = steps < 0 ? Qt::Key_Left : Qt::Key_Right;
    for (int i = 0; i < qAbs(steps); ++i)
        m_sink->sendKey(k);
}

// ---------------------------------------------------------------------------
// predictions

void KeyboardController::clearSuggestions()
{
    if (m_preview) {
        showPreviewSuggestions();
        return;
    }
    if (m_suggestions.isEmpty())
        return;
    m_suggestions.clear();
    m_suggestionsAreSwipe = false;
    Q_EMIT suggestionsChanged();
}

void KeyboardController::requestPredictions()
{
    if (!predictionActive()) {
        clearSuggestions();
        return;
    }
    const int count = qBound(1, m_settings->intValue(SettingKey::SuggestionCount), 5);
    const int level = autocorrectActive() ? m_settings->intValue(SettingKey::Autocorrect) : 0;
    m_engine->predict(m_composing, previousWord(), count + 2, level);
}

void KeyboardController::onPredicted(int seq, const PredictionResult &r)
{
    if (!m_engine || seq != m_engine->lastPredictSeq() || m_swipeActive)
        return;
    const int count = qBound(1, m_settings->intValue(SettingKey::SuggestionCount), 5);
    QVector<SuggestionItem> items;
    if (m_composing.isEmpty()) {
        for (const Suggestion &s : r.suggestions) {
            if (items.size() >= count)
                break;
            items.append({caseFor(s.word), caseFor(s.word), false});
        }
        m_autocorrect.clear();
    } else {
        m_autocorrect = autocorrectActive() ? r.autocorrect : QString();
        const QString typed = m_composing;
        items.append({r.typedIsKnown ? typed : QStringLiteral("“%1”").arg(typed), typed, false});
        for (const Suggestion &s : r.suggestions) {
            if (items.size() >= count)
                break;
            if (s.word == typed)
                continue;
            items.append({s.word, s.word, s.word == m_autocorrect});
        }
        // Keep the likely pick in the middle (easiest to reach) when there are 3.
        if (items.size() == 3 && !m_autocorrect.isEmpty() && items[1].commit != m_autocorrect
            && items[2].commit == m_autocorrect)
            std::swap(items[1], items[2]);
    }
    m_suggestions = items;
    m_suggestionsAreSwipe = false;
    Q_EMIT suggestionsChanged();
}

void KeyboardController::suggestionActivated(int index)
{
    if (!m_sink || index < 0 || index >= m_suggestions.size())
        return;
    const QString word = m_suggestions.at(index).commit;
    if (m_suggestionsAreSwipe && m_swipeWordLen > 0) {
        // Replace the swiped word, keeping its leading space and capitalisation.
        const QString replacement = (m_swipeSpace ? QStringLiteral(" ") : QString())
                                    + Predictor::applyCase(word, m_swipeWord);
        m_sink->commitText(replacement, -m_swipeWordLen, m_swipeWordLen);
        m_swipeWord = replacement.trimmed();
        m_swipeWordLen = replacement.size();
        if (m_engine)
            m_engine->learn(word);
        for (int i = 0; i < m_suggestions.size(); ++i)
            m_suggestions[i].highlight = i == index;
        Q_EMIT suggestionsChanged();
        return;
    }
    if (!m_composing.isEmpty()) {
        if (m_engine && word == m_composing && m_settings->boolValue(SettingKey::LearnWords))
            m_engine->learn(word, 2);
        m_composing.clear();
        m_autocorrect.clear();
        m_sink->commitText(word + QLatin1Char(' '));
    } else {
        const QString before = textBeforeCursor(1);
        const bool needSpace = !before.isEmpty() && !before.at(0).isSpace();
        m_sink->commitText((needSpace ? QStringLiteral(" ") : QString()) + word + QLatin1Char(' '));
    }
    m_lastWord = word;
    m_autoSpace = true;
    m_swipePendingSpace = false;
    m_swipeWordLen = 0;
    m_undo.valid = false;
    if (m_shift == Shift::Once)
        setShift(Shift::Off);
    updateAutoCaps();
    requestPredictions();
}

// ---------------------------------------------------------------------------
// swipe

void KeyboardController::swipeUpdated(const QVector<QPointF> &path)
{
    if (!m_engine)
        return;
    if (!m_swipeActive) {
        m_swipeActive = true;
        // Finish whatever was being typed; the swiped word follows it.
        if (!m_composing.isEmpty()) {
            commitComposing(false, QString());
            m_swipePendingSpace = true;
        }
    }
    if (m_swipeInFlight) {
        m_pendingSwipePath = path;
        return;
    }
    m_swipeInFlight = true;
    m_pendingSwipePath.clear();
    m_engine->decodeSwipe(path, previousWord(), 4);
}

void KeyboardController::swipeFinished(const QVector<QPointF> &path)
{
    if (!m_engine || !m_sink) {
        m_swipeActive = false;
        return;
    }
    if (!m_swipeActive && !m_composing.isEmpty()) {
        commitComposing(false, QString());
        m_swipePendingSpace = true;
    }
    m_swipeActive = false;
    m_swipeInFlight = false;
    m_pendingSwipePath.clear();
    m_finalSwipeSeq = m_engine->decodeSwipe(path, previousWord(), 8);
}

void KeyboardController::showSwipeSuggestions(const QVector<SwipeCandidate> &c, bool preview)
{
    const int count = qBound(1, m_settings->intValue(SettingKey::SuggestionCount), 5);
    QVector<SuggestionItem> items;
    for (int i = 0; i < c.size() && items.size() < count; ++i) {
        const QString w = caseFor(c[i].word);
        items.append({w, c[i].word, i == 0 && !preview});
    }
    m_suggestions = items;
    m_suggestionsAreSwipe = !preview;
    Q_EMIT suggestionsChanged();
}

void KeyboardController::onSwipeDecoded(int seq, const QVector<SwipeCandidate> &c, qint64 micros)
{
    Q_UNUSED(micros)
    if (seq == m_finalSwipeSeq) {
        m_finalSwipeSeq = -1;
        if (c.isEmpty() || !m_sink) {
            clearSuggestions();
            return;
        }
        const QString word = caseFor(c.first().word);
        const QString before = textBeforeCursor(1);
        const bool needSpace = m_swipePendingSpace || (!before.isEmpty() && !before.at(0).isSpace()
                                                       && before.at(0) != QLatin1Char('('));
        const QString out = (needSpace ? QStringLiteral(" ") : QString()) + word;
        m_sink->commitText(out);
        m_swipeWord = word;
        m_swipeSpace = needSpace;
        m_swipeWordLen = out.size();
        m_swipePendingSpace = true;
        m_autoSpace = false;
        m_undo.valid = false;
        m_lastWord = word;
        if (m_shift == Shift::Once)
            setShift(Shift::Off);
        showSwipeSuggestions(c, false);
        return;
    }
    // Live preview while the finger is still moving.
    m_swipeInFlight = false;
    if (!m_swipeActive)
        return;
    showSwipeSuggestions(c, true);
    if (!m_pendingSwipePath.isEmpty()) {
        const QVector<QPointF> p = m_pendingSwipePath;
        m_pendingSwipePath.clear();
        swipeUpdated(p);
    }
}
