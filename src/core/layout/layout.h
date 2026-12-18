#pragma once

#include <QHash>
#include <QJsonObject>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>
#include <QVector>

enum class KeyAction : quint8 {
    Char,       // commits `text`
    Shift,
    Backspace,
    Enter,
    Space,
    Tab,
    Symbols,    // switch to symbols page 1 ("?123")
    Symbols2,   // switch to symbols page 2 ("=\<")
    Letters,    // back to letters ("ABC")
    Globe,      // next language
};

enum class KeyStyle : quint8 { Normal, Special, Accent };

enum class LayerId : quint8 { Letters, Symbols, Symbols2, Number, Phone };

enum class ContentType : quint8 { Text, Email, Url, Number, Phone, Password };

// Popup entries that trigger actions instead of text.
namespace PopupAction {
inline const QString Settings = QStringLiteral("\u0001settings");
inline const QString Resize = QStringLiteral("\u0001resize");
inline const QString Hide = QStringLiteral("\u0001hide");
inline bool isAction(const QString &s) { return s.startsWith(QChar(1)); }
} // namespace PopupAction

struct Key {
    KeyAction action = KeyAction::Char;
    KeyStyle style = KeyStyle::Normal;
    QString text;          // lowercase/base text to commit
    QString upper;         // explicit shifted text (empty = derive from text)
    QString label;         // display label (empty = text)
    QStringList popup;     // long-press alternatives (base case)
    QString hint;          // small corner hint (also popup[0])
    qreal width = 1.0;     // in key units
    QRectF rect;           // hit cell in keyboard-area coordinates (set by place())
    bool isLetter = false; // part of the letter grid (swipe-able)

    QString shiftedText(const QString &locale = QString()) const;
    QString displayLabel(bool shifted) const;
};

struct Layer {
    LayerId id = LayerId::Letters;
    QVector<QVector<Key>> rows;
    qreal unitsWide = 10;  // width of the widest row in key units

    int keyCount() const;
    const Key *keyAt(int row, int col) const;
    // Hit test (rows are full-height bands, row edges extend to the sides).
    bool hit(const QPointF &p, int *row, int *col) const;
};

struct LayoutOptions {
    bool numberRow = true;
    bool tabKey = true;
    bool enterKey = true;
    bool symbolsKey = true;
    bool keyHints = true;
    bool globeKey = false;      // more than one language enabled
    ContentType contentType = ContentType::Text;
};

// A language's letter layout (part of a language pack). Format:
// {
//   "id": "qwerty", "name": "QWERTY", "direction": "ltr",
//   "rows": [["q","w",...], ["a",...], ["z",...]],
//   "popups": {"a": ["à","á",...]},
//   "upper":  {"ß": "ẞ"}
// }
// A row entry is either a string or {"text":"ß","upper":"ẞ","popup":[...],"width":1}.
class LetterLayout
{
public:
    bool load(const QString &path, QString *error = nullptr);
    bool loadJson(const QJsonObject &obj, QString *error = nullptr);

    QString id() const { return m_id; }
    QString name() const { return m_name; }
    bool isRtl() const { return m_rtl; }
    const QVector<QVector<Key>> &rows() const { return m_rows; }

    // Built-in fallback (US QWERTY) used when no pack is available.
    static LetterLayout fallback();

private:
    QString m_id, m_name;
    bool m_rtl = false;
    QVector<QVector<Key>> m_rows;
};

// Symbol / numeric pages shared by all languages (share/yumiboard/layouts).
class SymbolPages
{
public:
    bool load(const QString &dir, QString *error = nullptr);
    static const SymbolPages &instance();

    struct Page {
        QVector<QVector<Key>> rows;
        QVector<Key> extraRow;  // inserted on top when the number row is enabled
        bool autoBottomRow = true;
    };
    const Page *page(LayerId id) const;
    QStringList popupFor(const QString &text) const { return m_popups.value(text); }

private:
    QHash<int, Page> m_pages;
    QHash<QString, QStringList> m_popups;
};

namespace LayoutBuilder {

Layer build(const LetterLayout &letters, LayerId id, const LayoutOptions &opts,
            const SymbolPages &pages = SymbolPages::instance());

// Assign key rects inside `area` (keyboard coordinates, suggestion bar excluded).
void place(Layer &layer, const QRectF &area);

// Default layer for a content type.
LayerId defaultLayer(ContentType type);

} // namespace LayoutBuilder

Key keyFromJson(const QJsonValue &v);
