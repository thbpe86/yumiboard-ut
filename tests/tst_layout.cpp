#include "layout/layout.h"
#include "testutil.h"

#include <QtTest>

namespace {

int countAction(const Layer &l, KeyAction a)
{
    int n = 0;
    for (const auto &r : l.rows)
        for (const Key &k : r)
            n += k.action == a;
    return n;
}

const Key *findText(const Layer &l, const QString &t)
{
    for (const auto &r : l.rows)
        for (const Key &k : r)
            if (k.action == KeyAction::Char && k.text == t)
                return &k;
    return nullptr;
}

qreal rowUnits(const QVector<Key> &row)
{
    qreal u = 0;
    for (const Key &k : row)
        u += k.width;
    return u;
}

} // namespace

class TestLayout : public QObject
{
    Q_OBJECT

    LetterLayout m_qwerty;

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_qwerty.load(QStringLiteral(YUMIBOARD_TEST_SHARE_DIR "/packs/en_US/layouts/qwerty.json")));
        QCOMPARE(m_qwerty.rows().size(), 3);
    }

    void defaultsHaveAllOptionalKeys()
    {
        const LayoutOptions o; // defaults: everything on
        QVERIFY(o.numberRow && o.tabKey && o.enterKey && o.symbolsKey);
        const Layer l = LayoutBuilder::build(m_qwerty, LayerId::Letters, o);
        QCOMPARE(l.rows.size(), 5); // number row + 3 letter rows + bottom row
        QCOMPARE(l.rows.first().size(), 10);
        QCOMPARE(l.rows.first().first().text, QStringLiteral("1"));
        QCOMPARE(countAction(l, KeyAction::Tab), 1);
        QCOMPARE(countAction(l, KeyAction::Enter), 1);
        QCOMPARE(countAction(l, KeyAction::Symbols), 1);
        QCOMPARE(countAction(l, KeyAction::Shift), 1);
        QCOMPARE(countAction(l, KeyAction::Backspace), 1);
        QCOMPARE(countAction(l, KeyAction::Space), 1);
        QCOMPARE(countAction(l, KeyAction::Globe), 0);
        // Bottom row fills the full width.
        QCOMPARE(rowUnits(l.rows.last()), l.unitsWide);
    }

    void numberRowSpansElevenKeyLayouts()
    {
        // Danish has 11 keys on its top letter row (… p å): the 10 digits
        // must still span the full width.
        LetterLayout da;
        QVERIFY(da.load(QStringLiteral(YUMIBOARD_TEST_SHARE_DIR "/packs/da/layouts/danish.json")));
        const Layer l = LayoutBuilder::build(da, LayerId::Letters, LayoutOptions());
        QCOMPARE(l.rows.first().size(), 10);
        QCOMPARE(l.unitsWide, 11.0);
        QVERIFY(qFuzzyCompare(rowUnits(l.rows.first()), l.unitsWide));
    }

    void numberRowOff()
    {
        LayoutOptions o;
        o.numberRow = false;
        const Layer l = LayoutBuilder::build(m_qwerty, LayerId::Letters, o);
        QCOMPARE(l.rows.size(), 4);
        // Digits move to long-press hints on the top letter row.
        const Key *q = findText(l, QStringLiteral("q"));
        QVERIFY(q);
        QCOMPARE(q->hint, QStringLiteral("1"));
        QCOMPARE(q->popup.first(), QStringLiteral("1"));
        QCOMPARE(findText(l, QStringLiteral("p"))->hint, QStringLiteral("0"));
    }

    void tabEnterSymbolsOff()
    {
        LayoutOptions o;
        o.tabKey = false;
        o.enterKey = false;
        o.symbolsKey = false;
        const Layer l = LayoutBuilder::build(m_qwerty, LayerId::Letters, o);
        QCOMPARE(countAction(l, KeyAction::Tab), 0);
        QCOMPARE(countAction(l, KeyAction::Enter), 0);
        QCOMPARE(countAction(l, KeyAction::Symbols), 0);
        // Space grows to keep the row full.
        QCOMPARE(rowUnits(l.rows.last()), l.unitsWide);
        // Symbols are reachable by long-press instead.
        QCOMPARE(findText(l, QStringLiteral("a"))->popup.first(), QStringLiteral("@"));
        QCOMPARE(findText(l, QStringLiteral("z"))->popup.first(), QStringLiteral("*"));
    }

    void hintsCanBeHidden()
    {
        LayoutOptions o;
        o.numberRow = false;
        o.keyHints = false;
        const Layer l = LayoutBuilder::build(m_qwerty, LayerId::Letters, o);
        QVERIFY(findText(l, QStringLiteral("q"))->hint.isEmpty());
        QCOMPARE(findText(l, QStringLiteral("q"))->popup.first(), QStringLiteral("1"));
    }

    void globeWithSeveralLanguages()
    {
        LayoutOptions o;
        o.globeKey = true;
        const Layer l = LayoutBuilder::build(m_qwerty, LayerId::Letters, o);
        QCOMPARE(countAction(l, KeyAction::Globe), 1);
        QCOMPARE(rowUnits(l.rows.last()), l.unitsWide);
    }

    void contentTypes()
    {
        LayoutOptions o;
        o.contentType = ContentType::Email;
        Layer l = LayoutBuilder::build(m_qwerty, LayerId::Letters, o);
        QVERIFY(findText(l, QStringLiteral("@")));
        o.contentType = ContentType::Url;
        l = LayoutBuilder::build(m_qwerty, LayerId::Letters, o);
        QVERIFY(findText(l, QStringLiteral("/")));
        QVERIFY(findText(l, QStringLiteral("."))->popup.contains(QStringLiteral(".com")));
        QCOMPARE(LayoutBuilder::defaultLayer(ContentType::Number), LayerId::Number);
        QCOMPARE(LayoutBuilder::defaultLayer(ContentType::Phone), LayerId::Phone);
    }

    void symbolPages()
    {
        LayoutOptions o;
        Layer s = LayoutBuilder::build(m_qwerty, LayerId::Symbols, o);
        // Same row count as letters (number row on) so key heights do not jump.
        QCOMPARE(s.rows.size(), 5);
        QCOMPARE(countAction(s, KeyAction::Letters), 1);
        QCOMPARE(countAction(s, KeyAction::Symbols2), 1);
        QVERIFY(findText(s, QStringLiteral("$"))->popup.contains(QStringLiteral("€")));
        o.numberRow = false;
        s = LayoutBuilder::build(m_qwerty, LayerId::Symbols, o);
        QCOMPARE(s.rows.size(), 4);

        o.enterKey = false;
        const Layer n = LayoutBuilder::build(m_qwerty, LayerId::Number, o);
        QCOMPARE(n.rows.size(), 4);
        QCOMPARE(countAction(n, KeyAction::Enter), 0);
        QVERIFY(findText(n, QStringLiteral("5")));
    }

    void placementAndHitTest()
    {
        Layer l = LayoutBuilder::build(m_qwerty, LayerId::Letters, LayoutOptions());
        const QRectF area(0, 40, 400, 250);
        LayoutBuilder::place(l, area);
        for (const auto &row : l.rows) {
            for (const Key &k : row) {
                QVERIFY(k.rect.left() >= area.left() - 0.01);
                QVERIFY(k.rect.right() <= area.right() + 0.01);
            }
        }
        int r = -1, c = -1;
        const Key *q = findText(l, QStringLiteral("q"));
        QVERIFY(l.hit(q->rect.center(), &r, &c));
        QCOMPARE(l.keyAt(r, c)->text, QStringLiteral("q"));
        // The half-key gap left of "a" belongs to "a".
        const Key *a = findText(l, QStringLiteral("a"));
        QVERIFY(l.hit(QPointF(area.left() + 1, a->rect.center().y()), &r, &c));
        QCOMPARE(l.keyAt(r, c)->text, QStringLiteral("a"));
        // Below the keyboard -> bottom row.
        QVERIFY(l.hit(QPointF(200, area.bottom() + 20), &r, &c));
        QCOMPARE(r, l.rows.size() - 1);
    }

    void fallbackLayout()
    {
        const LetterLayout f = LetterLayout::fallback();
        QCOMPARE(f.rows().size(), 3);
    }
};

QTEST_GUILESS_MAIN(TestLayout)
#include "tst_layout.moc"
