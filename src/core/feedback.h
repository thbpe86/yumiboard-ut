#pragma once

#include <QObject>

class QSoundEffect;

// Key-press sound and vibration. Both are prepared once so the per-key cost is
// a non-blocking call.
//
// Haptics use Ubuntu Touch's hfd-service over D-Bus (com.lomiri.hfd); the
// call is fire-and-forget so a missing service never stalls typing.
class Feedback : public QObject
{
    Q_OBJECT
public:
    explicit Feedback(QObject *parent = nullptr);

    void setSoundEnabled(bool on);
    void setHapticsEnabled(bool on);

    void keyPress();
    void longPress();

private:
    void vibrate(int ms);

    bool m_sound = false;
    bool m_haptics = true;
    QSoundEffect *m_effect = nullptr;
};
