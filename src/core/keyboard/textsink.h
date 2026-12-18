#pragma once

#include <QString>
#include <Qt>

// Where the keyboard's output goes. Implemented by the Maliit input method
// (real text fields) and by the desktop preview / theme editor.
class TextSink
{
public:
    virtual ~TextSink() = default;

    // Commit `text`, first replacing `replaceLength` characters starting
    // `replaceStart` characters relative to the cursor (negative = before).
    virtual void commitText(const QString &text, int replaceStart = 0, int replaceLength = 0) = 0;
    virtual void setPreedit(const QString &text) = 0;
    virtual void sendKey(Qt::Key key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) = 0;
    // Text around the cursor, if the editor provides it.
    virtual bool surroundingText(QString *text, int *cursor) = 0;
    virtual void hideKeyboard() = 0;
    virtual void openSettings() {}
};
