#include "engine/dictionary.h"
#include "engine/dictionarybuilder.h"
#include "testutil.h"

#include <QBuffer>
#include <QTemporaryDir>
#include <QtTest>

class TestDictionary : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void roundTrip()
    {
        DictionaryBuilder b;
        b.setLocale(QStringLiteral("en_US"));
        b.addWord(QStringLiteral("the"), 222);
        b.addWord(QStringLiteral("then"), 150);
        b.addWord(QStringLiteral("they"), 180);
        b.addWord(QStringLiteral("Paris"), 120);
        b.addWord(QStringLiteral("café"), 90);
        b.addWord(QStringLiteral("don't"), 160);
        b.addBigram(QStringLiteral("the"), QStringLiteral("then"), 2);

        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("t.tkd"));
        QVERIFY(b.write(path));

        Dictionary d;
        QString err;
        QVERIFY2(d.open(path, &err), qPrintable(err));
        QCOMPARE(d.wordCount(), 6u);
        QCOMPARE(d.locale(), QStringLiteral("en_US"));
        QVERIFY(d.find(QStringLiteral("the")) != 0);
        QVERIFY(d.find(QStringLiteral("th")) == 0); // prefix is not a word
        QCOMPARE(d.frequency(QStringLiteral("they")), 180);
        QCOMPARE(d.frequency(QStringLiteral("café")), 90);
        QCOMPARE(d.frequency(QStringLiteral("unknown")), 0);

        // Case-insensitive lookup returns the canonical spelling.
        QString canonical;
        QCOMPARE(d.frequency(QStringLiteral("paris"), &canonical), 120);
        QCOMPARE(canonical, QStringLiteral("Paris"));
        QCOMPARE(d.frequency(QStringLiteral("THE")), 222);

        const quint32 the = d.find(QStringLiteral("the"));
        const quint32 then = d.find(QStringLiteral("then"));
        QCOMPARE(d.wordAt(then), QStringLiteral("then"));
        QCOMPARE(d.bigramFrequency(the, then), 2);
        QCOMPARE(d.bigramsFrom(the).size(), 1);
        QCOMPARE(d.bigramFrequency(then, the), 0);

        // maxFreq is propagated for pruning.
        QCOMPARE(int(d.node(d.root()).maxFreq), 222);
    }

    void parseCombined()
    {
        const QByteArray src =
            "dictionary=main:en_us,locale=en_US,description=English (US),date=1,version=54\n"
            " word=the,f=222,flags=,originalFreq=222\n"
            "  bigram=first,f=1\n"
            " word=first,f=180\n"
            " word=sex,f=135,flags=,originalFreq=135,possibly_offensive=true\n"
            " word=aint,f=0,not_a_word=true\n"
            "  shortcut=ain't,f=whitelist\n";
        QBuffer buf;
        buf.setData(src);
        buf.open(QIODevice::ReadOnly);
        DictionaryBuilder b;
        QVERIFY(b.parse(&buf));
        QCOMPARE(b.locale(), QStringLiteral("en_US"));
        QCOMPARE(b.wordCount(), 2); // offensive and not_a_word are skipped
        Dictionary d;
        QVERIFY(d.openData(b.build()));
        const quint32 the = d.find(QStringLiteral("the"));
        QVERIFY(d.bigramFrequency(the, d.find(QStringLiteral("first"))) > 0);
        QCOMPARE(d.frequency(QStringLiteral("sex")), 0);
    }

    void parsePlainWithCounts()
    {
        QBuffer buf;
        buf.setData("hello 1000\nworld 10\nrare 1\n");
        buf.open(QIODevice::ReadOnly);
        DictionaryBuilder b;
        QVERIFY(b.parse(&buf));
        Dictionary d;
        QVERIFY(d.openData(b.build()));
        QCOMPARE(d.frequency(QStringLiteral("hello")), 255);
        QVERIFY(d.frequency(QStringLiteral("world")) > d.frequency(QStringLiteral("rare")));
        QVERIFY(d.frequency(QStringLiteral("rare")) >= 1);
    }

    void maxWordsKeepsMostFrequent()
    {
        DictionaryBuilder::Options o;
        o.maxWords = 2;
        DictionaryBuilder b(o);
        b.addWord(QStringLiteral("a"), 10);
        b.addWord(QStringLiteral("b"), 200);
        b.addWord(QStringLiteral("c"), 100);
        Dictionary d;
        QVERIFY(d.openData(b.build()));
        QCOMPARE(d.wordCount(), 2u);
        QCOMPARE(d.frequency(QStringLiteral("a")), 0);
        QCOMPARE(d.frequency(QStringLiteral("b")), 200);
    }

    void rejectsCorruptFiles()
    {
        Dictionary d;
        QString err;
        QVERIFY(!d.openData(QByteArray("nonsense"), &err));
        QVERIFY(!err.isEmpty());

        DictionaryBuilder b;
        b.addWord(QStringLiteral("word"), 100);
        QByteArray data = b.build();
        // Point a child range past the end of the node table.
        auto *nodes = reinterpret_cast<tkd::Node *>(data.data() + sizeof(tkd::Header));
        nodes[0].firstChild = 9999;
        QVERIFY(!d.openData(data, &err));
        // Truncated file.
        QVERIFY(!d.openData(b.build().left(70), &err));
    }

    void folding()
    {
        QCOMPARE(foldWord(QStringLiteral("Café")), QStringLiteral("cafe"));
        QCOMPARE(foldWord(QStringLiteral("don't")), QStringLiteral("dont"));
        QCOMPARE(foldWord(QStringLiteral("Ärger")), QStringLiteral("arger"));
        QCOMPARE(foldChar('-'), 0u);
    }

    void bundledEnglishDictionary()
    {
        TestEnvironment env;
        Dictionary d;
        const QString path = QStringLiteral(YUMIBOARD_TEST_SHARE_DIR "/packs/en_US/words.tkd");
        if (!QFile::exists(path))
            QSKIP("bundled dictionary not generated");
        QVERIFY(d.open(path));
        QVERIFY(d.wordCount() > 50000);
        QVERIFY(d.frequency(QStringLiteral("the")) > 200);
        QVERIFY(d.frequency(QStringLiteral("keyboard")) > 0);
    }
};

QTEST_GUILESS_MAIN(TestDictionary)
#include "tst_dictionary.moc"
