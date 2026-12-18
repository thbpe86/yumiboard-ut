#include "layout.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QtMath>

// Resources compiled into the static core library must be registered
// explicitly; doing it here keeps every consumer working.
static void initCoreResources()
{
    static bool done = false;
    if (!done) {
        done = true;
        Q_INIT_RESOURCE(yumiboard_core);
    }
}

// ---------------------------------------------------------------------------
// Key / Layer

QString Key::shiftedText(const QString &locale) const
{
    if (!upper.isEmpty())
        return upper;
    if (locale.isEmpty())
        return text.toUpper();
    return QLocale(locale).toUpper(text);
}

QString Key::displayLabel(bool shifted) const
{
    if (!label.isEmpty())
        return label;
    return shifted ? shiftedText() : text;
}

int Layer::keyCount() const
{
    int n = 0;
    for (const auto &r : rows)
        n += r.size();
    return n;
}

const Key *Layer::keyAt(int row, int col) const
{
    if (row < 0 || row >= rows.size() || col < 0 || col >= rows[row].size())
        return nullptr;
    return &rows[row][col];
}

bool Layer::hit(const QPointF &p, int *row, int *col) const
{
    if (rows.isEmpty())
        return false;
    // Rows are uniform bands; find by comparing against each row's band.
    int r = 0;
    for (int i = 0; i < rows.size(); ++i) {
        if (rows[i].isEmpty())
            continue;
        r = i;
        if (p.y() < rows[i].first().rect.bottom())
            break;
    }
    const auto &keys = rows[r];
    if (keys.isEmpty())
        return false;
    // Binary search on x; the first/last key own the space beyond the row.
    int lo = 0, hi = keys.size() - 1;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (p.x() < keys[mid].rect.right())
            hi = mid;
        else
            lo = mid + 1;
    }
    if (row)
        *row = r;
    if (col)
        *col = lo;
    return true;
}

// ---------------------------------------------------------------------------
// JSON

static KeyAction actionFromCode(const QString &code, bool *ok)
{
    static const QHash<QString, KeyAction> map = {
        {QStringLiteral("shift"), KeyAction::Shift},
        {QStringLiteral("backspace"), KeyAction::Backspace},
        {QStringLiteral("enter"), KeyAction::Enter},
        {QStringLiteral("space"), KeyAction::Space},
        {QStringLiteral("tab"), KeyAction::Tab},
        {QStringLiteral("symbols"), KeyAction::Symbols},
        {QStringLiteral("symbols2"), KeyAction::Symbols2},
        {QStringLiteral("letters"), KeyAction::Letters},
        {QStringLiteral("globe"), KeyAction::Globe},
    };
    auto it = map.constFind(code);
    *ok = it != map.cend();
    return *ok ? it.value() : KeyAction::Char;
}

static QStringList stringList(const QJsonValue &v)
{
    QStringList out;
    for (const QJsonValue &e : v.toArray()) {
        const QString s = e.toString();
        if (!s.isEmpty())
            out << s;
    }
    return out;
}

static KeyStyle defaultStyle(KeyAction a)
{
    switch (a) {
    case KeyAction::Char:
    case KeyAction::Space:
        return KeyStyle::Normal;
    case KeyAction::Enter:
        return KeyStyle::Accent;
    default:
        return KeyStyle::Special;
    }
}

Key keyFromJson(const QJsonValue &v)
{
    Key k;
    if (v.isString()) {
        k.text = v.toString();
        return k;
    }
    const QJsonObject o = v.toObject();
    bool ok = false;
    if (o.contains(QStringLiteral("code")))
        k.action = actionFromCode(o.value(QStringLiteral("code")).toString(), &ok);
    k.text = o.value(QStringLiteral("text")).toString();
    k.upper = o.value(QStringLiteral("upper")).toString();
    k.label = o.value(QStringLiteral("label")).toString();
    k.popup = stringList(o.value(QStringLiteral("popup")));
    k.width = o.value(QStringLiteral("width")).toDouble(1.0);
    if (k.action == KeyAction::Space && k.text.isEmpty())
        k.text = QStringLiteral(" ");
    k.style = defaultStyle(k.action);
    const QString style = o.value(QStringLiteral("style")).toString();
    if (style == QLatin1String("special"))
        k.style = KeyStyle::Special;
    else if (style == QLatin1String("accent"))
        k.style = KeyStyle::Accent;
    else if (style == QLatin1String("normal"))
        k.style = KeyStyle::Normal;
    return k;
}

static QVector<Key> rowFromJson(const QJsonValue &v)
{
    QVector<Key> row;
    for (const QJsonValue &e : v.toArray())
        row.append(keyFromJson(e));
    return row;
}

// ---------------------------------------------------------------------------
// LetterLayout

bool LetterLayout::load(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!doc.isObject()) {
        if (error)
            *error = pe.errorString();
        return false;
    }
    return loadJson(doc.object(), error);
}

bool LetterLayout::loadJson(const QJsonObject &obj, QString *error)
{
    m_id = obj.value(QStringLiteral("id")).toString();
    m_name = obj.value(QStringLiteral("name")).toString(m_id);
    m_rtl = obj.value(QStringLiteral("direction")).toString() == QLatin1String("rtl");
    m_rows.clear();

    const QJsonObject popups = obj.value(QStringLiteral("popups")).toObject();
    const QJsonObject uppers = obj.value(QStringLiteral("upper")).toObject();
    for (const QJsonValue &rv : obj.value(QStringLiteral("rows")).toArray()) {
        QVector<Key> row = rowFromJson(rv);
        for (Key &k : row) {
            if (k.action != KeyAction::Char || k.text.isEmpty())
                continue;
            k.isLetter = true;
            if (k.popup.isEmpty())
                k.popup = stringList(popups.value(k.text));
            if (k.upper.isEmpty())
                k.upper = uppers.value(k.text).toString();
        }
        if (!row.isEmpty())
            m_rows.append(row);
    }
    if (m_rows.isEmpty()) {
        if (error)
            *error = QStringLiteral("layout has no rows");
        return false;
    }
    return true;
}

LetterLayout LetterLayout::fallback()
{
    initCoreResources();
    LetterLayout l;
    l.load(QStringLiteral(":/yumiboard/qwerty.json"));
    return l;
}

// ---------------------------------------------------------------------------
// SymbolPages

static LayerId layerFromName(const QString &n, bool *ok)
{
    *ok = true;
    if (n == QLatin1String("symbols")) return LayerId::Symbols;
    if (n == QLatin1String("symbols2")) return LayerId::Symbols2;
    if (n == QLatin1String("number")) return LayerId::Number;
    if (n == QLatin1String("phone")) return LayerId::Phone;
    *ok = false;
    return LayerId::Letters;
}

bool SymbolPages::load(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    m_pages.clear();
    m_popups.clear();
    const QJsonObject popups = root.value(QStringLiteral("popups")).toObject();
    for (auto it = popups.begin(); it != popups.end(); ++it)
        m_popups.insert(it.key(), stringList(it.value()));
    const QJsonObject pages = root.value(QStringLiteral("pages")).toObject();
    for (auto it = pages.begin(); it != pages.end(); ++it) {
        bool ok = false;
        const LayerId id = layerFromName(it.key(), &ok);
        if (!ok)
            continue;
        const QJsonObject po = it.value().toObject();
        Page p;
        for (const QJsonValue &rv : po.value(QStringLiteral("rows")).toArray())
            p.rows.append(rowFromJson(rv));
        p.extraRow = rowFromJson(po.value(QStringLiteral("extraRow")));
        p.autoBottomRow = po.value(QStringLiteral("autoBottomRow")).toBool(true);
        m_pages.insert(int(id), p);
    }
    if (m_pages.isEmpty()) {
        if (error)
            *error = QStringLiteral("no symbol pages");
        return false;
    }
    return true;
}

const SymbolPages &SymbolPages::instance()
{
    static const SymbolPages pages = [] {
        initCoreResources();
        SymbolPages p;
        p.load(QStringLiteral(":/yumiboard/symbols.json"));
        return p;
    }();
    return pages;
}

const SymbolPages::Page *SymbolPages::page(LayerId id) const
{
    auto it = m_pages.constFind(int(id));
    return it == m_pages.cend() ? nullptr : &it.value();
}

// ---------------------------------------------------------------------------
// LayoutBuilder

namespace {

Key special(KeyAction a, qreal width, const QString &label = QString())
{
    Key k;
    k.action = a;
    k.width = width;
    k.label = label;
    k.style = defaultStyle(a);
    if (a == KeyAction::Space)
        k.text = QStringLiteral(" ");
    return k;
}

qreal rowUnits(const QVector<Key> &row)
{
    qreal u = 0;
    for (const Key &k : row)
        u += k.width;
    return u;
}

const QStringList kDigits = {
    QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3"), QStringLiteral("4"),
    QStringLiteral("5"), QStringLiteral("6"), QStringLiteral("7"), QStringLiteral("8"),
    QStringLiteral("9"), QStringLiteral("0"),
};

// Long-press symbols placed on the 2nd and 3rd letter rows when the symbols
// key is turned off (same idea as Gboard's "long press for symbols").
const QStringList kSymbolHints2 = {
    QStringLiteral("@"), QStringLiteral("#"), QStringLiteral("$"), QStringLiteral("_"),
    QStringLiteral("&"), QStringLiteral("-"), QStringLiteral("+"), QStringLiteral("("),
    QStringLiteral(")"), QStringLiteral("/"), QStringLiteral("=")
};
const QStringList kSymbolHints3 = {
    QStringLiteral("*"), QStringLiteral("\""), QStringLiteral("'"), QStringLiteral(":"),
    QStringLiteral(";"), QStringLiteral("!"), QStringLiteral("?"), QStringLiteral("%"),
    QStringLiteral("<"), QStringLiteral(">")
};

void addHint(Key &k, const QString &hint, bool visible)
{
    k.popup.removeAll(hint);
    k.popup.prepend(hint);
    if (visible)
        k.hint = hint;
}

void fillPopups(QVector<Key> &row, const SymbolPages &pages)
{
    for (Key &k : row) {
        if (k.action == KeyAction::Char && k.popup.isEmpty())
            k.popup = pages.popupFor(k.text);
    }
}

QVector<Key> numberRow(const SymbolPages &pages)
{
    QVector<Key> row;
    for (const QString &d : kDigits) {
        Key k;
        k.text = d;
        k.popup = pages.popupFor(d);
        row.append(k);
    }
    return row;
}

QVector<Key> bottomRow(LayerId id, const LayoutOptions &o, qreal unitsWide, const SymbolPages &pages)
{
    QVector<Key> row;
    const bool letters = id == LayerId::Letters;
    if (!letters || o.symbolsKey)
        row.append(special(letters ? KeyAction::Symbols : KeyAction::Letters, 1.5,
                           letters ? QStringLiteral("?123") : QStringLiteral("ABC")));
    if (o.tabKey)
        row.append(special(KeyAction::Tab, 1.0));
    if (o.globeKey)
        row.append(special(KeyAction::Globe, 1.0));

    Key comma;
    comma.style = KeyStyle::Special;
    switch (o.contentType) {
    case ContentType::Email: comma.text = QStringLiteral("@"); break;
    case ContentType::Url: comma.text = QStringLiteral("/"); break;
    default: comma.text = QStringLiteral(","); break;
    }
    comma.popup = QStringList{PopupAction::Settings, PopupAction::Resize, PopupAction::Hide};
    if (comma.text != QLatin1String(","))
        comma.popup.append(QStringLiteral(","));
    row.append(comma);

    const int spaceIndex = row.size();
    row.append(special(KeyAction::Space, 1.0));

    Key period;
    period.text = QStringLiteral(".");
    period.style = KeyStyle::Special;
    if (o.contentType == ContentType::Url || o.contentType == ContentType::Email)
        period.popup = pages.popupFor(QStringLiteral(".url"));
    if (period.popup.isEmpty())
        period.popup = pages.popupFor(QStringLiteral("."));
    row.append(period);

    if (o.enterKey)
        row.append(special(KeyAction::Enter, 1.5));

    qreal others = 0;
    for (int i = 0; i < row.size(); ++i) {
        if (i != spaceIndex)
            others += row[i].width;
    }
    row[spaceIndex].width = qMax<qreal>(2.0, unitsWide - others);
    return row;
}

void dropDisabled(QVector<Key> &row, const LayoutOptions &o)
{
    for (int i = row.size() - 1; i >= 0; --i) {
        const KeyAction a = row[i].action;
        if ((a == KeyAction::Tab && !o.tabKey) || (a == KeyAction::Enter && !o.enterKey))
            row.remove(i);
    }
}

} // namespace

namespace LayoutBuilder {

LayerId defaultLayer(ContentType type)
{
    switch (type) {
    case ContentType::Number: return LayerId::Number;
    case ContentType::Phone: return LayerId::Phone;
    default: return LayerId::Letters;
    }
}

Layer build(const LetterLayout &letters, LayerId id, const LayoutOptions &o, const SymbolPages &pages)
{
    Layer L;
    L.id = id;

    if (id == LayerId::Letters) {
        L.rows = letters.rows();
        if (L.rows.isEmpty())
            L.rows = LetterLayout::fallback().rows();
        qreal base = 0;
        for (const auto &r : L.rows)
            base = qMax(base, rowUnits(r));
        base = qMax<qreal>(base, 10);

        // Digits: a real row, or long-press hints on the first letter row.
        if (o.numberRow) {
            // Full width even when the letter rows are wider than 10 keys
            // (Danish, Russian...).
            QVector<Key> digits = numberRow(pages);
            if (!digits.isEmpty())
                for (Key &k : digits)
                    k.width = base / digits.size();
            L.rows.prepend(digits);
        } else {
            auto &top = L.rows[0];
            for (int i = 0; i < top.size() && i < kDigits.size(); ++i)
                addHint(top[i], kDigits[i], o.keyHints);
        }
        const int firstLetterRow = o.numberRow ? 1 : 0;
        if (!o.symbolsKey) {
            for (int r = firstLetterRow + 1, n = 0; r < L.rows.size() && n < 2; ++r, ++n) {
                const QStringList &hints = n == 0 ? kSymbolHints2 : kSymbolHints3;
                auto &row = L.rows[r];
                for (int i = 0; i < row.size() && i < hints.size(); ++i)
                    addHint(row[i], hints[i], o.keyHints);
            }
        }

        // Shift + backspace around the last letter row.
        auto &last = L.rows.last();
        const qreal side = qMax<qreal>(1.0, (base - rowUnits(last)) / 2.0);
        last.prepend(special(KeyAction::Shift, side));
        last.append(special(KeyAction::Backspace, side));

        L.rows.append(bottomRow(id, o, base, pages));
    } else {
        const SymbolPages::Page *page = pages.page(id);
        if (!page)
            return build(letters, LayerId::Letters, o, pages);
        L.rows = page->rows;
        if (o.numberRow && !page->extraRow.isEmpty())
            L.rows.prepend(page->extraRow);
        for (auto &row : L.rows) {
            fillPopups(row, pages);
            dropDisabled(row, o);
        }
        qreal base = 0;
        for (const auto &r : L.rows)
            base = qMax(base, rowUnits(r));
        if (page->autoBottomRow)
            L.rows.append(bottomRow(id, o, qMax<qreal>(base, 10), pages));
    }

    L.unitsWide = 0;
    for (const auto &r : L.rows)
        L.unitsWide = qMax(L.unitsWide, rowUnits(r));
    return L;
}

void place(Layer &layer, const QRectF &area)
{
    const int n = layer.rows.size();
    if (n == 0 || layer.unitsWide <= 0)
        return;
    const qreal rowH = area.height() / n;
    const qreal unit = area.width() / layer.unitsWide;
    for (int r = 0; r < n; ++r) {
        auto &row = layer.rows[r];
        const qreal w = rowUnits(row) * unit;
        qreal x = area.left() + (area.width() - w) / 2.0;
        const qreal y = area.top() + r * rowH;
        for (Key &k : row) {
            k.rect = QRectF(x, y, k.width * unit, rowH);
            x += k.width * unit;
        }
    }
}

} // namespace LayoutBuilder
