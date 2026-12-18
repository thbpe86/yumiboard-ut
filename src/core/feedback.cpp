#include "feedback.h"
#include "paths.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDataStream>
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <QtMath>

#ifdef YUMIBOARD_HAVE_MULTIMEDIA
#include <QSoundEffect>
#endif

namespace {

// A short, soft click synthesised once into the cache directory.
QString clickWav()
{
    const QString path = Paths::cacheDir() + QStringLiteral("/click.wav");
    if (QFileInfo::exists(path))
        return path;
    const int rate = 44100;
    const int samples = rate * 18 / 1000;
    QByteArray pcm;
    pcm.reserve(samples * 2);
    quint32 seed = 22222;
    for (int i = 0; i < samples; ++i) {
        const double t = double(i) / rate;
        const double env = qExp(-t * 450.0);
        seed = seed * 1664525u + 1013904223u;
        const double noise = (double(seed >> 9) / double(1u << 23)) * 2.0 - 1.0;
        const double tone = qSin(2 * M_PI * 1900 * t);
        const qint16 v = qint16(qBound(-1.0, (0.55 * tone + 0.45 * noise) * env, 1.0) * 9000);
        pcm.append(char(v & 0xff));
        pcm.append(char((v >> 8) & 0xff));
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return QString();
    QDataStream ds(&f);
    ds.setByteOrder(QDataStream::LittleEndian);
    ds.writeRawData("RIFF", 4);
    ds << quint32(36 + pcm.size());
    ds.writeRawData("WAVEfmt ", 8);
    ds << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2) << quint16(2) << quint16(16);
    ds.writeRawData("data", 4);
    ds << quint32(pcm.size());
    ds.writeRawData(pcm.constData(), pcm.size());
    return path;
}

} // namespace

Feedback::Feedback(QObject *parent)
    : QObject(parent)
{
}

void Feedback::setSoundEnabled(bool on)
{
    m_sound = on;
#ifdef YUMIBOARD_HAVE_MULTIMEDIA
    if (on && !m_effect) {
        m_effect = new QSoundEffect(this);
        m_effect->setSource(QUrl::fromLocalFile(clickWav()));
        m_effect->setVolume(0.35);
    }
#endif
}

void Feedback::setHapticsEnabled(bool on)
{
    m_haptics = on;
}

void Feedback::keyPress()
{
    if (m_haptics)
        vibrate(10);
#ifdef YUMIBOARD_HAVE_MULTIMEDIA
    if (m_sound && m_effect)
        m_effect->play();
#endif
}

void Feedback::longPress()
{
    if (m_haptics)
        vibrate(25);
}

void Feedback::vibrate(int ms)
{
    // Ubuntu Touch's maliit-server.service sets HFD_USE_PRIVILEGED_INTERFACE=1
    // so keyboard feedback is not muted by the "Other vibrations" setting; the
    // stock keyboard then uses hfd's privileged object. Do the same.
    static const QString path = qEnvironmentVariableIntValue("HFD_USE_PRIVILEGED_INTERFACE") == 1
                                    ? QStringLiteral("/com/lomiri/hfd/privileged")
                                    : QStringLiteral("/com/lomiri/hfd");
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("com.lomiri.hfd"), path,
                                                      QStringLiteral("com.lomiri.hfd.Vibrator"),
                                                      QStringLiteral("vibrate"));
    msg << ms;
    QDBusConnection::systemBus().call(msg, QDBus::NoBlock);
}
