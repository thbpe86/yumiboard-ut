#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

class QFileSystemWatcher;

// Shared keyboard settings, stored as an ini file (Paths::settingsFile()).
//
// Both the plugin and the settings app instantiate this class. Writes are
// saved immediately; every instance watches the file and re-reads it, so a
// change made in the settings app is applied live by the running keyboard.
//
// QML usage:  settings.revision, settings.get("numberRow")
//             settings.set("numberRow", false)
class Settings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    explicit Settings(QObject *parent = nullptr, bool watch = true);
    ~Settings() override;

    // Every known key with its default value.
    static const QVariantMap &defaults();

    Q_INVOKABLE QVariant get(const QString &key) const;
    Q_INVOKABLE void set(const QString &key, const QVariant &value);
    Q_INVOKABLE void reset(const QString &key);
    Q_INVOKABLE void resetAll();
    Q_INVOKABLE QVariant defaultValue(const QString &key) const { return defaults().value(key); }

    int revision() const { return m_revision; }

    // Typed accessors used by the C++ keyboard.
    bool boolValue(const QString &key) const { return get(key).toBool(); }
    int intValue(const QString &key) const { return get(key).toInt(); }
    double realValue(const QString &key) const { return get(key).toDouble(); }
    QString stringValue(const QString &key) const { return get(key).toString(); }
    QStringList languages() const;
    // Layout chosen for a language ("" = the pack's default).
    Q_INVOKABLE QString layoutFor(const QString &language) const;
    Q_INVOKABLE void setLayoutFor(const QString &language, const QString &layout);

    void reload();

Q_SIGNALS:
    void changed();
    void valueChanged(const QString &key);

private:
    void save();
    void onFileChanged();
    void rewatch();

    QVariantMap m_values;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer m_reloadTimer;
    int m_revision = 0;
};

// Setting keys (avoid typos at call sites).
namespace SettingKey {
inline const QString HeightPortrait = QStringLiteral("layout/heightPortrait");
inline const QString HeightLandscape = QStringLiteral("layout/heightLandscape");
inline const QString WidthPortrait = QStringLiteral("layout/widthPortrait");
inline const QString WidthLandscape = QStringLiteral("layout/widthLandscape");
inline const QString Alignment = QStringLiteral("layout/alignment"); // left|center|right
inline const QString NumberRow = QStringLiteral("layout/numberRow"); // portrait only
// Empty space under the bottom row, in dp, for rounded screen corners.
inline const QString BottomPadding = QStringLiteral("layout/bottomPadding");
inline const QString TabKey = QStringLiteral("layout/tabKey");
inline const QString EnterKey = QStringLiteral("layout/enterKey");
inline const QString SymbolsKey = QStringLiteral("layout/symbolsKey");
inline const QString KeyHints = QStringLiteral("layout/keyHints");

inline const QString Swipe = QStringLiteral("typing/swipe");
inline const QString SwipeTrail = QStringLiteral("typing/swipeTrail");
inline const QString Autocorrect = QStringLiteral("typing/autocorrect"); // 0 off, 1 normal, 2 aggressive
inline const QString Suggestions = QStringLiteral("typing/suggestions");
inline const QString SuggestionCount = QStringLiteral("typing/suggestionCount");
inline const QString AutoCaps = QStringLiteral("typing/autoCaps");
inline const QString DoubleSpacePeriod = QStringLiteral("typing/doubleSpacePeriod");
inline const QString LearnWords = QStringLiteral("typing/learnWords");
inline const QString LongPressMs = QStringLiteral("typing/longPressMs");
inline const QString BackspaceWords = QStringLiteral("typing/backspaceWords"); // hold: delete words

inline const QString Sound = QStringLiteral("feedback/sound");
inline const QString Haptics = QStringLiteral("feedback/haptics");
inline const QString KeyPreview = QStringLiteral("feedback/keyPreview");

inline const QString Theme = QStringLiteral("theme/id");
inline const QString FollowSystemTheme = QStringLiteral("theme/followSystem");
inline const QString DarkTheme = QStringLiteral("theme/darkId");

inline const QString Languages = QStringLiteral("languages/enabled");
inline const QString ActiveLanguage = QStringLiteral("languages/active");
inline const QString LanguageLayouts = QStringLiteral("languages/layouts"); // ["de=german", ...]

inline const QString PackIndexUrl = QStringLiteral("packs/indexUrl");             // "" = build default
inline const QString PreviousMaliitActive = QStringLiteral("setup/previousActive"); // restored on deactivate
inline const QString PreviousMaliitEnabled = QStringLiteral("setup/previousEnabled");
} // namespace SettingKey
