#include "engine/dictionary.h"
#include "engine/predictor.h"
#include "engine/userdict.h"
#include "layout/layout.h"
#include "testutil.h"

#include <QtTest>

class TestPredictor : public QObject
{
    Q_OBJECT
    Dictionary m_dict;
    Predictor m_pred;
    TestEnvironment m_env;

private Q_SLOTS:
    void initTestCase()
    {
        const QString path = QStringLiteral(YUMIBOARD_TEST_SHARE_DIR "/packs/en_US/words.tkd");
        if (!QFile::exists(path))
            QSKIP("bundled dictionary not generated");
        QVERIFY(m_dict.open(path));
        LetterLayout qwerty = LetterLayout::fallback();
        Layer l = LayoutBuilder::build(qwerty, LayerId::Letters, LayoutOptions());
        LayoutBuilder::place(l, QRectF(0, 0, 400, 260));
        SwipeKeyMap map;
        for (const auto &row : l.rows)
            for (const Key &k : row)
                if (k.isLetter) {
                    map.add(k.text.at(0).unicode(), map.centers.size());
                    map.centers << k.rect.center();
                    map.keySize = k.rect.size();
                }
        m_pred.setKeyMap(map);
    }

    void completions()
    {
        const auto r = m_pred.predict(QStringLiteral("keyb"), QString(), m_dict, nullptr, 3, 1);
        QVERIFY(!r.suggestions.isEmpty());
        QStringList words;
        for (const auto &s : r.suggestions)
            words << s.word;
        QVERIFY2(words.contains(QStringLiteral("keyboard")), qPrintable(words.join(',')));
    }

    void autocorrect_data()
    {
        QTest::addColumn<QString>("typed");
        QTest::addColumn<QString>("expected");
        QTest::newRow("transposition") << "teh" << "the";
        QTest::newRow("transposition 2") << "thsi" << "this";
        QTest::newRow("missing letter") << "wrld" << "world";
        QTest::newRow("adjacent key") << "tje" << "the";
        QTest::newRow("double letter") << "tomorow" << "tomorrow";
        QTest::newRow("extra letter") << "beautifull" << "beautiful";
        QTest::newRow("transposed test") << "tset" << "test";
        QTest::newRow("capital kept") << "Teh" << "The";
        QTest::newRow("apostrophe") << "dont" << "don't";
    }

    void autocorrect()
    {
        QFETCH(QString, typed);
        QFETCH(QString, expected);
        const auto r = m_pred.predict(typed, QString(), m_dict, nullptr, 4, 1);
        QStringList words;
        for (const auto &s : r.suggestions)
            words << s.word;
        QVERIFY2(r.autocorrect == expected,
                 qPrintable(QStringLiteral("%1 -> '%2' (suggestions: %3)").arg(typed, r.autocorrect, words.join(','))));
    }

    void knownWordsAreLeftAlone()
    {
        for (const char *w : {"the", "house", "Paris", "hello", "keyboard"}) {
            const auto r = m_pred.predict(QString::fromLatin1(w), QString(), m_dict, nullptr, 3, 1);
            QVERIFY2(r.typedIsKnown, w);
            QVERIFY2(r.autocorrect.isEmpty(), w);
        }
    }

    void autocorrectOff()
    {
        const auto r = m_pred.predict(QStringLiteral("teh"), QString(), m_dict, nullptr, 3, 0);
        QVERIFY(r.autocorrect.isEmpty());
    }

    void userWordsAreKnown()
    {
        UserDictionary u;
        u.learn(QStringLiteral("lomiri"), 2);
        const auto r = m_pred.predict(QStringLiteral("lomiri"), QString(), m_dict, &u, 3, 2);
        QVERIFY(r.typedIsKnown);
        QVERIFY(r.autocorrect.isEmpty());
        const auto c = m_pred.predict(QStringLiteral("lomi"), QString(), m_dict, &u, 3, 1);
        bool found = false;
        for (const auto &s : c.suggestions)
            found |= s.word == QLatin1String("lomiri");
        QVERIFY(found);
    }

    void nextWord()
    {
        const auto r = m_pred.predict(QString(), QStringLiteral("the"), m_dict, nullptr, 3, 1);
        QVERIFY(!r.suggestions.isEmpty());
    }

    void userDictionaryPersistence()
    {
        const QString path = m_env.data.filePath(QStringLiteral("u.txt"));
        {
            UserDictionary u;
            u.load(path);
            u.learn(QStringLiteral("foo"));
            u.learn(QStringLiteral("foo"));
            u.learn(QStringLiteral("x1")); // digits are not learned
            QVERIFY(u.contains(QStringLiteral("foo")));
            QVERIFY(u.save());
        }
        UserDictionary u;
        u.load(path);
        QCOMPARE(u.count(QStringLiteral("foo")), 2);
        QCOMPARE(u.count(QStringLiteral("x1")), 0);
    }

    void applyCase()
    {
        QCOMPARE(Predictor::applyCase(QStringLiteral("hello"), QStringLiteral("Hel")), QStringLiteral("Hello"));
        QCOMPARE(Predictor::applyCase(QStringLiteral("hello"), QStringLiteral("HEL")), QStringLiteral("HELLO"));
        QCOMPARE(Predictor::applyCase(QStringLiteral("Paris"), QStringLiteral("par")), QStringLiteral("Paris"));
    }
};

QTEST_GUILESS_MAIN(TestPredictor)
#include "tst_predictor.moc"
