#include "lomiriosksettings.h"

#include <QLoggingCategory>
#include <QMetaObject>

#include <dlfcn.h>

Q_LOGGING_CATEGORY(lcOsk, "yumiboard.plugin")

namespace {
const char *Schema = "com.lomiri.keyboard.maliit";
const char *DisableHeightKey = "disable-height";

// The few GIO/GObject functions used, resolved from libgio at run time.
struct Gio {
    using SourceGetDefault = void *(*)();
    using SourceLookup = void *(*)(void *source, const char *id, int recursive);
    using SchemaHasKey = int (*)(void *schema, const char *key);
    using SchemaUnref = void (*)(void *schema);
    using SettingsNew = void *(*)(const char *id);
    using GetBoolean = int (*)(void *settings, const char *key);
    using SignalConnectData = unsigned long (*)(void *instance, const char *signal, void (*handler)(),
                                                void *data, void *destroy, int flags);
    using ObjectUnref = void (*)(void *object);

    SourceGetDefault sourceGetDefault = nullptr;
    SourceLookup sourceLookup = nullptr;
    SchemaHasKey schemaHasKey = nullptr;
    SchemaUnref schemaUnref = nullptr;
    SettingsNew settingsNew = nullptr;
    GetBoolean getBoolean = nullptr;
    SignalConnectData signalConnectData = nullptr;
    ObjectUnref objectUnref = nullptr;
    bool ok = false;

    static const Gio &get()
    {
        static const Gio g = load();
        return g;
    }

    static Gio load()
    {
        Gio g;
        void *lib = dlopen("libgio-2.0.so.0", RTLD_LAZY | RTLD_NOLOAD);
        if (!lib)
            lib = dlopen("libgio-2.0.so.0", RTLD_LAZY);
        if (!lib)
            return g;
        g.sourceGetDefault = reinterpret_cast<SourceGetDefault>(dlsym(lib, "g_settings_schema_source_get_default"));
        g.sourceLookup = reinterpret_cast<SourceLookup>(dlsym(lib, "g_settings_schema_source_lookup"));
        g.schemaHasKey = reinterpret_cast<SchemaHasKey>(dlsym(lib, "g_settings_schema_has_key"));
        g.schemaUnref = reinterpret_cast<SchemaUnref>(dlsym(lib, "g_settings_schema_unref"));
        g.settingsNew = reinterpret_cast<SettingsNew>(dlsym(lib, "g_settings_new"));
        g.getBoolean = reinterpret_cast<GetBoolean>(dlsym(lib, "g_settings_get_boolean"));
        g.signalConnectData = reinterpret_cast<SignalConnectData>(dlsym(lib, "g_signal_connect_data"));
        g.objectUnref = reinterpret_cast<ObjectUnref>(dlsym(lib, "g_object_unref"));
        g.ok = g.sourceGetDefault && g.sourceLookup && g.schemaHasKey && g.schemaUnref && g.settingsNew
            && g.getBoolean && g.signalConnectData && g.objectUnref;
        return g;
    }
};
} // namespace

LomiriOskSettings::LomiriOskSettings(QObject *parent)
    : QObject(parent)
{
    const Gio &g = Gio::get();
    if (!g.ok)
        return;
    // g_settings_new() aborts the process for an unknown schema: check first.
    void *source = g.sourceGetDefault();
    void *schema = source ? g.sourceLookup(source, Schema, 1) : nullptr;
    if (!schema)
        return;
    const bool hasKey = g.schemaHasKey(schema, DisableHeightKey);
    g.schemaUnref(schema);
    if (!hasKey)
        return;
    m_settings = g.settingsNew(Schema);
    if (!m_settings)
        return;
    // Delivered from the GLib main loop, which Qt's event dispatcher runs.
    g.signalConnectData(m_settings, "changed", reinterpret_cast<void (*)()>(&LomiriOskSettings::onChanged), this,
                        nullptr, 0);
    qCInfo(lcOsk) << "Lomiri OSK settings: disable-height" << disableHeight();
}

LomiriOskSettings::~LomiriOskSettings()
{
    if (m_settings)
        Gio::get().objectUnref(m_settings); // also drops the signal handler
}

bool LomiriOskSettings::disableHeight() const
{
    return m_settings && Gio::get().getBoolean(m_settings, DisableHeightKey);
}

void LomiriOskSettings::onChanged(void *, const char *key, void *self)
{
    if (key && qstrcmp(key, DisableHeightKey) == 0) {
        auto *s = static_cast<LomiriOskSettings *>(self);
        qCInfo(lcOsk) << "Lomiri OSK settings: disable-height" << s->disableHeight();
        QMetaObject::invokeMethod(s, &LomiriOskSettings::changed, Qt::QueuedConnection);
    }
}
