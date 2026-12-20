#include "settings.h"
#include "testutil.h"

#include <QSignalSpy>
#include <QtTest>

class TestSettings : public QObject
{
    Q_OBJECT
    TestEnvironment m_env;

private Q_SLOTS:
    void optionalKeysDefaults()
    {
        Settings s(nullptr, false);
        QVERIFY(s.boolValue(SettingKey::NumberRow));
        QVERIFY(!s.boolValue(SettingKey::TabKey)); // the only one off
        QVERIFY(s.boolValue(SettingKey::EnterKey));
        QVERIFY(s.boolValue(SettingKey::SymbolsKey));
        QCOMPARE(s.languages(), QStringList{QStringLiteral("en_US")});
    }

    void persistsAcrossInstances()
    {
        {
            Settings s(nullptr, false);
            s.set(SettingKey::TabKey, true);
            s.set(SettingKey::HeightPortrait, 0.33);
            s.set(SettingKey::Languages, QStringList{QStringLiteral("en_US"), QStringLiteral("de")});
        }
        Settings s(nullptr, false);
        QVERIFY(s.boolValue(SettingKey::TabKey));
        QCOMPARE(s.realValue(SettingKey::HeightPortrait), 0.33);
        QCOMPARE(s.languages().size(), 2);
        s.reset(SettingKey::TabKey);
        QVERIFY(!s.boolValue(SettingKey::TabKey));
        s.resetAll();
    }

    void liveReloadBetweenProcesses()
    {
        // Two instances stand in for the settings app and the keyboard plugin.
        Settings keyboard(nullptr, true);
        Settings app(nullptr, false);
        QSignalSpy spy(&keyboard, &Settings::valueChanged);
        app.set(SettingKey::NumberRow, false);
        QTRY_VERIFY_WITH_TIMEOUT(!keyboard.boolValue(SettingKey::NumberRow), 3000);
        QVERIFY(spy.contains({SettingKey::NumberRow}));
        app.set(SettingKey::NumberRow, true);
        QTRY_VERIFY_WITH_TIMEOUT(keyboard.boolValue(SettingKey::NumberRow), 3000);
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
