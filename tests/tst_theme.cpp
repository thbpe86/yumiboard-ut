#include "paths.h"
#include "testutil.h"
#include "theme/theme.h"
#include "theme/themestore.h"

#include <QDir>
#include <QJsonDocument>
#include <QtTest>

class TestTheme : public QObject
{
    Q_OBJECT
    TestEnvironment m_env;

private Q_SLOTS:
    void bundledThemesAreComplete()
    {
        const QStringList expected = {
            QStringLiteral("suru-light"), QStringLiteral("suru-dark"), QStringLiteral("amoled-black"),
            QStringLiteral("high-contrast"), QStringLiteral("ocean"), QStringLiteral("solarized-dark"),
        };
        ThemeStore store;
        QCOMPARE(store.all().size(), expected.size());
        for (const QString &id : expected) {
            QVERIFY2(store.isBuiltin(id), qPrintable(id));
            QFile f(Paths::bundledThemesDir() + QLatin1Char('/') + id + QStringLiteral(".json"));
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            // Every schema field is set explicitly (no silent fallbacks).
            const Theme t = Theme::fromJson(o);
            for (const Theme::Field &field : Theme::schema()) {
                QVERIFY2(t.values().contains(field.key), qPrintable(id + QLatin1Char(' ') + field.key));
            }
            QVERIFY(t.color(QStringLiteral("key.color")).isValid());
        }
    }

    void sanitizesValues()
    {
        Theme t;
        t.setValue(QStringLiteral("key.color"), QStringLiteral("not a colour"));
        QCOMPARE(t.color(QStringLiteral("key.color")), QColor(Theme::defaults().value(QStringLiteral("key.color")).toString()));
        t.setValue(QStringLiteral("key.radius"), 500);
        QCOMPARE(t.number(QStringLiteral("key.radius")), 24.0); // clamped to schema max
        t.setValue(QStringLiteral("unknown.field"), 3);
        QVERIFY(!t.values().contains(QStringLiteral("unknown.field")));
    }

    void jsonRoundTrip()
    {
        Theme t;
        t.id = QStringLiteral("x");
        t.name = QStringLiteral("X");
        t.dark = true;
        t.setValue(QStringLiteral("trail.width"), 9.5);
        t.setValue(QStringLiteral("accent.color"), QStringLiteral("#123456"));
        const Theme u = Theme::fromJson(t.toJson());
        QCOMPARE(u.name, QStringLiteral("X"));
        QVERIFY(u.dark);
        QCOMPARE(u.number(QStringLiteral("trail.width")), 9.5);
        QCOMPARE(u.color(QStringLiteral("accent.color")), QColor(QStringLiteral("#123456")));
    }

    void storeEditing()
    {
        ThemeStore store;
        // Editing a built-in theme saves a copy and never overwrites it.
        QVariantMap values = store.values(QStringLiteral("ocean"));
        values.insert(QStringLiteral("key.radius"), 2);
        const QString id = store.save(QStringLiteral("ocean"), QStringLiteral("My Ocean"), true, values);
        QCOMPARE(id, QStringLiteral("my-ocean"));
        QVERIFY(!store.isBuiltin(id));
        QCOMPARE(store.theme(id).number(QStringLiteral("key.radius")), 2.0);
        QCOMPARE(store.theme(QStringLiteral("ocean")).number(QStringLiteral("key.radius")), 9.0);

        const QString copy = store.duplicate(id, QString());
        QCOMPARE(copy, QStringLiteral("my-ocean-copy"));
        QCOMPARE(store.duplicate(id, QStringLiteral("My Ocean")), QStringLiteral("my-ocean-2"));

        // Export / import.
        const QString exported = store.exportTheme(id, m_env.data.path());
        QVERIFY(QFile::exists(exported));
        QVERIFY(store.remove(id));
        QVERIFY(!store.contains(id));
        const QString imported = store.importTheme(exported);
        QVERIFY(!imported.isEmpty());
        QCOMPARE(store.theme(imported).number(QStringLiteral("key.radius")), 2.0);

        QVERIFY(!store.remove(QStringLiteral("suru-light")));
    }

    void slugify()
    {
        QCOMPARE(Theme::slugify(QStringLiteral("  Hello, World! ")), QStringLiteral("hello-world"));
        QCOMPARE(Theme::slugify(QStringLiteral("../../etc")), QStringLiteral("etc"));
        QCOMPARE(Theme::slugify(QStringLiteral("???")), QStringLiteral("theme"));
    }
};

QTEST_GUILESS_MAIN(TestTheme)
#include "tst_theme.moc"
