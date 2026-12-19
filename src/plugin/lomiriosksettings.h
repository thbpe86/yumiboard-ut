#pragma once

#include <QObject>

// Lomiri's settings for the on-screen keyboard (GSettings schema
// com.lomiri.keyboard.maliit), as far as YumiBoard follows them.
//
// disable-height: Lomiri sets it in desktop (convergence) mode and when the
// OSK is disabled. The keyboard then reports a height of 0 to apps, so their
// windows are not shrunk to make room; the keyboard floats over them.
//
// GIO is loaded at run time (maliit-server already has it), so the plugin
// needs no GLib headers to build and works where the schema is missing
// (desktop testing): every value then keeps its default.
class LomiriOskSettings : public QObject
{
    Q_OBJECT

public:
    explicit LomiriOskSettings(QObject *parent = nullptr);
    ~LomiriOskSettings() override;

    bool available() const { return m_settings != nullptr; }
    bool disableHeight() const;

Q_SIGNALS:
    void changed();

private:
    static void onChanged(void *settings, const char *key, void *self);

    void *m_settings = nullptr; // GSettings*
};
