// PackManager: index parsing and download verification (the parts that
// handle untrusted network data), plus the per-language layout setting.

#include "packmanager.h"
#include "settings.h"
#include "testutil.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

class TestPackManager : public QObject
{
    Q_OBJECT

    static QJsonObject file(const QString &path, const QByteArray &content, bool compressed = false)
    {
        return QJsonObject{
            {QStringLiteral("path"), path},
            {QStringLiteral("url"), QStringLiteral("de/") + path},
            {QStringLiteral("sha256"), QString::fromLatin1(QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex())},
            {QStringLiteral("size"), content.size()},
            {QStringLiteral("compressed"), compressed},
        };
    }
    static QByteArray index(const QJsonArray &packs)
    {
        return QJsonDocument(QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("packs"), packs}}).toJson();
    }
    static QJsonObject pack(const QString &id, const QJsonArray &files)
    {
        return QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("name"), id}, {QStringLiteral("version"), 2},
                           {QStringLiteral("files"), files}};
    }

private Q_SLOTS:
    void safeNames()
    {
        QVERIFY(PackManager::isSafeId(QStringLiteral("de")));
        QVERIFY(PackManager::isSafeId(QStringLiteral("pt_PT")));
        QVERIFY(!PackManager::isSafeId(QStringLiteral("../x")));
        QVERIFY(!PackManager::isSafeId(QStringLiteral("de/fr")));
        QVERIFY(PackManager::isSafePath(QStringLiteral("layouts/qwertz.json")));
        QVERIFY(!PackManager::isSafePath(QStringLiteral("../../.bashrc")));
        QVERIFY(!PackManager::isSafePath(QStringLiteral("/etc/passwd")));
        QVERIFY(!PackManager::isSafePath(QStringLiteral("layouts//x")));
        QVERIFY(!PackManager::isSafePath(QStringLiteral("a/./b")));
    }

    void parseIndexDropsUnsafeEntries()
    {
        const QJsonObject manifest = file(QStringLiteral("manifest.json"), "{}");
        const QJsonArray packs{
            pack(QStringLiteral("de"), {manifest, file(QStringLiteral("words.tkd"), "abc", true)}),
            pack(QStringLiteral("../evil"), {manifest}),                                   // bad id
            pack(QStringLiteral("fr"), {manifest, file(QStringLiteral("../x"), "abc")}),  // bad path
            pack(QStringLiteral("it"), {file(QStringLiteral("words.tkd"), "abc")}),       // no manifest
        };
        QString e;
        const QVariantList l = PackManager::parseIndex(index(packs), &e);
        QVERIFY(e.isEmpty());
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().toMap().value(QStringLiteral("id")).toString(), QStringLiteral("de"));

        PackManager::parseIndex("not json", &e);
        QVERIFY(!e.isEmpty());
    }

    void verifyFile()
    {
        const QByteArray content = QByteArray("hello dictionary ").repeated(500);
        const QVariantMap plain = file(QStringLiteral("words.tkd"), content).toVariantMap();
        QString e;
        QCOMPARE(PackManager::verifyFile(plain, content, &e), content);
        QVERIFY(e.isEmpty());

        QByteArray tampered = content;
        tampered[3] = 'X';
        QVERIFY(PackManager::verifyFile(plain, tampered, &e).isEmpty());
        QVERIFY(!e.isEmpty());

        // qCompress format, as produced by tools/packbuilder
        const QVariantMap packed = file(QStringLiteral("words.tkd"), content, true).toVariantMap();
        e.clear();
        QCOMPARE(PackManager::verifyFile(packed, qCompress(content, 9), &e), content);
        QVERIFY(e.isEmpty());

        // announced size differs from the index: rejected before inflating
        QByteArray bomb = qCompress(QByteArray(content.size() * 4, 'a'));
        QVERIFY(PackManager::verifyFile(packed, bomb, &e).isEmpty());
        QVERIFY(!e.isEmpty());
    }

    void layoutPreference()
    {
        TestEnvironment env;
        Settings s(nullptr, false);
        QCOMPARE(s.layoutFor(QStringLiteral("de")), QString());
        s.setLayoutFor(QStringLiteral("de"), QStringLiteral("german"));
        s.setLayoutFor(QStringLiteral("fr"), QStringLiteral("qwerty"));
        s.setLayoutFor(QStringLiteral("de"), QStringLiteral("qwerty"));
        QCOMPARE(s.layoutFor(QStringLiteral("de")), QStringLiteral("qwerty"));
        QCOMPARE(s.layoutFor(QStringLiteral("fr")), QStringLiteral("qwerty"));
        QCOMPARE(s.get(SettingKey::LanguageLayouts).toStringList().size(), 2);

        Settings reread(nullptr, false);
        QCOMPARE(reread.layoutFor(QStringLiteral("de")), QStringLiteral("qwerty"));
        s.setLayoutFor(QStringLiteral("de"), QString());
        QCOMPARE(s.layoutFor(QStringLiteral("de")), QString());
    }
};

QTEST_GUILESS_MAIN(TestPackManager)
#include "tst_packmanager.moc"
