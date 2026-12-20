#include "settings.h"

#include <algorithm>
#include "paths.h"

#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSettings>

const QVariantMap &Settings::defaults()
{
    static const QVariantMap d = {
        {SettingKey::HeightPortrait, 0.36},
        {SettingKey::HeightLandscape, 0.56},
        {SettingKey::BottomPadding, 20},
        {SettingKey::WidthPortrait, 1.0},
        {SettingKey::WidthLandscape, 1.0},
        {SettingKey::Alignment, QStringLiteral("center")},
        // The optional rows/keys: all on by default except Tab.
        {SettingKey::NumberRow, true},
        {SettingKey::TabKey, false},
        {SettingKey::EnterKey, true},
        {SettingKey::SymbolsKey, true},
        {SettingKey::KeyHints, true},

        {SettingKey::Swipe, true},
        {SettingKey::SwipeTrail, true},
        {SettingKey::Autocorrect, 1},
        {SettingKey::Suggestions, true},
        {SettingKey::SuggestionCount, 3},
        {SettingKey::AutoCaps, true},
        {SettingKey::DoubleSpacePeriod, true},
        {SettingKey::LearnWords, true},
        {SettingKey::LongPressMs, 300},
        {SettingKey::BackspaceWords, true},

        {SettingKey::Sound, false},
        {SettingKey::Haptics, true},
        {SettingKey::KeyPreview, true},

        {SettingKey::Theme, QStringLiteral("suru-light")},
        {SettingKey::FollowSystemTheme, true},
        {SettingKey::DarkTheme, QStringLiteral("suru-dark")},

        {SettingKey::Languages, QStringList{QStringLiteral("en_US")}},
        {SettingKey::ActiveLanguage, QStringLiteral("en_US")},
        {SettingKey::LanguageLayouts, QStringList()},
        {SettingKey::PackIndexUrl, QString()},
        {SettingKey::PreviousMaliitActive, QString()},
        {SettingKey::PreviousMaliitEnabled, QStringList()},
    };
    return d;
}

Settings::Settings(QObject *parent, bool watch)
    : QObject(parent)
{
    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(40);
    connect(&m_reloadTimer, &QTimer::timeout, this, &Settings::reload);

    reload();

    if (watch) {
        m_watcher = new QFileSystemWatcher(this);
        connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &Settings::onFileChanged);
        connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &Settings::onFileChanged);
        rewatch();
    }
}

Settings::~Settings() = default;

void Settings::rewatch()
{
    if (!m_watcher)
        return;
    const QString file = Paths::settingsFile();
    const QString dir = QFileInfo(file).absolutePath();
    if (!m_watcher->directories().contains(dir))
        m_watcher->addPath(dir);
    // QSettings replaces the file atomically, which drops the watch.
    if (QFileInfo::exists(file) && !m_watcher->files().contains(file))
        m_watcher->addPath(file);
}

void Settings::onFileChanged()
{
    rewatch();
    // Reloading is cheap and only emits when a value actually differs, so our
    // own writes are filtered out naturally.
    m_reloadTimer.start();
}

static QVariant coerce(const QVariant &value, const QVariant &like)
{
    if (!like.isValid())
        return value;
    switch (like.userType()) {
    case QMetaType::Bool:
        if (value.userType() == QMetaType::QString)
            return value.toString() == QLatin1String("true") || value.toString() == QLatin1String("1");
        return value.toBool();
    case QMetaType::Int:
        return value.toInt();
    case QMetaType::Double:
        return value.toDouble();
    case QMetaType::QStringList:
        if (value.userType() == QMetaType::QString)
            return value.toString().isEmpty() ? QStringList() : QStringList{value.toString()};
        return value.toStringList();
    default:
        return value.toString();
    }
}

void Settings::reload()
{
    QSettings s(Paths::settingsFile(), QSettings::IniFormat);
    QVariantMap next;
    for (auto it = defaults().cbegin(); it != defaults().cend(); ++it) {
        if (s.contains(it.key()))
            next.insert(it.key(), coerce(s.value(it.key()), it.value()));
    }
    if (next == m_values && m_revision > 0)
        return;
    QStringList changedKeys;
    for (auto it = defaults().cbegin(); it != defaults().cend(); ++it) {
        if (next.value(it.key()) != m_values.value(it.key()))
            changedKeys << it.key();
    }
    m_values = next;
    ++m_revision;
    for (const QString &k : qAsConst(changedKeys))
        Q_EMIT valueChanged(k);
    Q_EMIT changed();
}

QVariant Settings::get(const QString &key) const
{
    auto it = m_values.constFind(key);
    if (it != m_values.cend())
        return it.value();
    return defaults().value(key);
}

void Settings::set(const QString &key, const QVariant &value)
{
    const QVariant v = coerce(value, defaults().value(key));
    if (get(key) == v && m_values.contains(key))
        return;
    m_values.insert(key, v);
    save();
    ++m_revision;
    Q_EMIT valueChanged(key);
    Q_EMIT changed();
}

void Settings::reset(const QString &key)
{
    if (!m_values.contains(key))
        return;
    m_values.remove(key);
    save();
    ++m_revision;
    Q_EMIT valueChanged(key);
    Q_EMIT changed();
}

void Settings::resetAll()
{
    m_values.clear();
    save();
    ++m_revision;
    Q_EMIT changed();
}

QStringList Settings::languages() const
{
    QStringList l = get(SettingKey::Languages).toStringList();
    l.removeAll(QString());
    if (l.isEmpty())
        l << QStringLiteral("en_US");
    return l;
}

QString Settings::layoutFor(const QString &language) const
{
    const QString prefix = language + QLatin1Char('=');
    for (const QString &e : get(SettingKey::LanguageLayouts).toStringList()) {
        if (e.startsWith(prefix))
            return e.mid(prefix.size());
    }
    return QString();
}

void Settings::setLayoutFor(const QString &language, const QString &layout)
{
    const QString prefix = language + QLatin1Char('=');
    QStringList l = get(SettingKey::LanguageLayouts).toStringList();
    l.erase(std::remove_if(l.begin(), l.end(), [&](const QString &e) { return e.isEmpty() || e.startsWith(prefix); }),
            l.end());
    if (!layout.isEmpty())
        l << prefix + layout;
    set(SettingKey::LanguageLayouts, l);
}

void Settings::save()
{
    QSettings s(Paths::settingsFile(), QSettings::IniFormat);
    s.clear();
    for (auto it = m_values.cbegin(); it != m_values.cend(); ++it)
        s.setValue(it.key(), it.value());
    s.sync();
    rewatch();
}
