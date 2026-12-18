// Swipe decoder accuracy and speed on the bundled English dictionary.
//
// For the 1000 most frequent words a synthetic gesture is generated through
// the key centres (with Gaussian jitter, as a finger would), decoded, and the
// rank of the intended word recorded.

#include "engine/dictionary.h"
#include "engine/swipedecoder.h"
#include "engine/userdict.h"
#include "layout/layout.h"
#include "testutil.h"

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QtTest>
#include <algorithm>

class TestSwipe : public QObject
{
    Q_OBJECT

    Dictionary m_dict;
    SwipeDecoder m_decoder;
    QHash<QChar, QPointF> m_centers;
    QSizeF m_keySize;

    QVector<QPointF> gesture(const QString &word, double noise, QRandomGenerator &rng) const
    {
        QVector<QPointF> pts;
        for (const QChar c : word)
            pts << m_centers.value(c);
        QVector<QPointF> out;
        auto jitter = [&](const QPointF &p, double scale) {
            // Box-Muller
            const double u1 = qMax(1e-9, rng.generateDouble()), u2 = rng.generateDouble();
            const double r = std::sqrt(-2 * std::log(u1));
            return p + QPointF(r * std::cos(2 * M_PI * u2) * scale * m_keySize.width(),
                               r * std::sin(2 * M_PI * u2) * scale * m_keySize.height());
        };
        // Each key is hit with an offset; the path between is a straight stroke.
        QVector<QPointF> anchors;
        for (const QPointF &p : pts)
            anchors << jitter(p, noise);
        for (int i = 0; i + 1 < anchors.size(); ++i)
            for (int s = 0; s < 12; ++s)
                out << anchors[i] + (anchors[i + 1] - anchors[i]) * (s / 12.0);
        out << anchors.last();
        if (anchors.size() == 1)
            out << anchors.last() + QPointF(1, 1);
        return out;
    }

private Q_SLOTS:
    void initTestCase()
    {
        const QString path = QStringLiteral(YUMIBOARD_TEST_SHARE_DIR "/packs/en_US/words.tkd");
        if (!QFile::exists(path))
            QSKIP("bundled dictionary not generated");
        QVERIFY(m_dict.open(path));

        LetterLayout qwerty;
        QVERIFY(qwerty.load(QStringLiteral(YUMIBOARD_TEST_SHARE_DIR "/packs/en_US/layouts/qwerty.json")));
        Layer l = LayoutBuilder::build(qwerty, LayerId::Letters, LayoutOptions());
        LayoutBuilder::place(l, QRectF(0, 0, 400, 260)); // a typical portrait phone
        SwipeKeyMap map;
        for (const auto &row : l.rows) {
            for (const Key &k : row) {
                if (!k.isLetter)
                    continue;
                map.add(k.text.at(0).unicode(), map.centers.size());
                map.centers << k.rect.center();
                m_centers.insert(k.text.at(0), k.rect.center());
                map.keySize = k.rect.size();
            }
        }
        m_keySize = map.keySize;
        m_decoder.setKeyMap(map);
    }

    void accuracy_data()
    {
        QTest::addColumn<double>("noise");
        QTest::addColumn<double>("minTop1");
        QTest::addColumn<double>("minTop3");
        QTest::newRow("precise") << 0.0 << 0.90 << 0.98;
        QTest::newRow("sloppy finger") << 0.18 << 0.85 << 0.95;
    }

    void accuracy()
    {
        QFETCH(double, noise);
        QFETCH(double, minTop1);
        QFETCH(double, minTop3);

        // The 1000 most frequent plain a-z words of 2+ letters.
        QVector<QPair<int, QString>> words;
        for (quint32 i = 1; i < m_dict.nodeCount(); ++i) {
            const int f = m_dict.node(i).freq;
            if (!f)
                continue;
            const QString w = m_dict.wordAt(i);
            if (w.size() < 2)
                continue;
            bool plain = true;
            for (const QChar c : w)
                plain &= c >= QLatin1Char('a') && c <= QLatin1Char('z');
            if (plain)
                words.append({f, w});
        }
        std::sort(words.begin(), words.end(), [](const auto &a, const auto &b) {
            return a.first != b.first ? a.first > b.first : a.second < b.second;
        });
        words.resize(qMin(1000, words.size()));

        QRandomGenerator rng(1234);
        int top1 = 0, top3 = 0;
        QVector<qint64> times;
        QStringList misses;
        for (const auto &w : qAsConst(words)) {
            const QVector<QPointF> path = gesture(w.second, noise, rng);
            QElapsedTimer t;
            t.start();
            const auto res = m_decoder.decode(path, m_dict, nullptr, 0, 3);
            times << t.nsecsElapsed() / 1000;
            int rank = -1;
            for (int i = 0; i < res.size(); ++i) {
                if (res[i].word.compare(w.second, Qt::CaseInsensitive) == 0) {
                    rank = i;
                    break;
                }
            }
            top1 += rank == 0;
            top3 += rank >= 0 && rank < 3;
            if (rank != 0 && misses.size() < 25)
                misses << w.second + QStringLiteral("->") + (res.isEmpty() ? QStringLiteral("?") : res.first().word);
        }
        std::sort(times.begin(), times.end());
        const double n = words.size();
        qInfo("noise %.2f: top1 %.1f%%  top3 %.1f%%  decode median %lld us  p95 %lld us  max %lld us",
              noise, 100 * top1 / n, 100 * top3 / n, times[times.size() / 2],
              times[int(times.size() * 0.95)], times.last());
        qInfo("sample misses: %s", qPrintable(misses.join(QStringLiteral(", "))));
        QVERIFY(top1 / n >= minTop1);
        QVERIFY(top3 / n >= minTop3);
    }

    void contextAndUserWords()
    {
        // A learned word that is not in the dictionary can be swiped.
        UserDictionary user;
        user.learn(QStringLiteral("ubports"), 3);
        QRandomGenerator rng(7);
        const auto res = m_decoder.decode(gesture(QStringLiteral("ubports"), 0.0, rng), m_dict, &user, 0, 5);
        QVERIFY(!res.isEmpty());
        QCOMPARE(res.first().word, QStringLiteral("ubports"));
    }

    void ownKeysBeatFolding()
    {
        // Russian has both и and й keys; Spanish ñ next to n; a plain é only
        // exists as a popup of e.
        SwipeKeyMap map;
        map.add(QChar(0x0438).unicode(), 0); // и
        map.add(QChar(0x0439).unicode(), 1); // й
        map.add('n', 2);
        map.add(QChar(0x00F1).unicode(), 3); // ñ
        map.add('e', 4);
        map.centers.resize(5);
        QCOMPARE(map.keyFor(0x0439), 1);
        QCOMPARE(map.keyFor(0x0419), 1); // Й
        QCOMPARE(map.keyFor(0x0438), 0);
        QCOMPARE(map.keyFor(0x00F1), 3);
        QCOMPARE(map.keyFor(0x00E9), 4); // é -> e
        QCOMPARE(map.keyFor('\''), int(SwipeKeyMap::Ignored));
        QCOMPARE(map.keyFor('q'), int(SwipeKeyMap::NotOnKeyboard));
    }

    void rejectsGarbage()
    {
        QVERIFY(m_decoder.decode({}, m_dict).isEmpty());
        QVERIFY(m_decoder.decode({QPointF(1, 1)}, m_dict).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestSwipe)
#include "tst_swipe.moc"
