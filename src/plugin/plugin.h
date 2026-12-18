#pragma once

#include <QObject>
#include <maliit/plugins/inputmethodplugin.h>

// Entry point loaded by maliit-server.
class YumiBoardPlugin : public QObject, public Maliit::Plugins::InputMethodPlugin
{
    Q_OBJECT
    Q_INTERFACES(Maliit::Plugins::InputMethodPlugin)
    Q_PLUGIN_METADATA(IID "org.maliit.plugins.InputMethodPlugin/1.1")

public:
    QString name() const override;
    MAbstractInputMethod *createInputMethod(MAbstractInputMethodHost *host) override;
    QSet<Maliit::HandlerState> supportedStates() const override;
};
