#pragma once

#include "theme.h"

#include <QObject>
#include <QVariantList>

class QFileSystemWatcher;

// Bundled themes (read-only, <share>/themes) plus user themes
// (<data>/themes). User themes with the same id shadow bundled ones.
class ThemeStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    explicit ThemeStore(QObject *parent = nullptr, bool watch = false);

    int revision() const { return m_revision; }

    QVector<Theme> all() const;
    Theme theme(const QString &id) const;  // falls back to the defaults
    bool contains(const QString &id) const;

    // ---- QML API -----------------------------------------------------------
    // [{id, name, builtin, dark, background, key, special, accent, text}]
    Q_INVOKABLE QVariantList themes() const;
    Q_INVOKABLE QVariantMap values(const QString &id) const;
    Q_INVOKABLE QVariantMap info(const QString &id) const;
    Q_INVOKABLE QVariantList schema() const;
    // Saves a user theme. Returns the id actually used ("" on failure).
    Q_INVOKABLE QString save(const QString &id, const QString &name, bool dark, const QVariantMap &values);
    // Copy of `id` under a new unique id/name. Returns the new id.
    Q_INVOKABLE QString duplicate(const QString &id, const QString &newName);
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE bool isBuiltin(const QString &id) const;
    Q_INVOKABLE QString exportTheme(const QString &id, const QString &path) const;
    Q_INVOKABLE QString importTheme(const QString &pathOrUrl);
    Q_INVOKABLE QString uniqueId(const QString &name) const;
    // Lomiri's dark mode (~/.config/lomiri-ui-toolkit/theme.ini). A watching
    // store emits changed() when it flips, so the keyboard follows live.
    Q_INVOKABLE static bool systemPrefersDark();

Q_SIGNALS:
    void changed();

private:
    void bump();
    static QString systemThemeFile();

    QFileSystemWatcher *m_watcher = nullptr;
    int m_revision = 0;
};
