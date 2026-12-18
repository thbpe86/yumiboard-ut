#include "userdict.h"

#include <QFile>
#include <QSaveFile>
#include <QTextStream>
#include <QtMath>

void UserDictionary::load(const QString &path)
{
    m_path = path;
    m_counts.clear();
    m_dirty = false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    QTextStream ts(&f);
    ts.setCodec("UTF-8");
    while (!ts.atEnd()) {
        const QString line = ts.readLine();
        const int tab = line.indexOf(QLatin1Char('\t'));
        if (tab <= 0)
            continue;
        const int c = line.midRef(tab + 1).toInt();
        if (c > 0)
            m_counts.insert(line.left(tab), c);
    }
}

bool UserDictionary::save()
{
    if (!m_dirty || m_path.isEmpty())
        return true;
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    QTextStream ts(&f);
    ts.setCodec("UTF-8");
    for (auto it = m_counts.cbegin(); it != m_counts.cend(); ++it)
        ts << it.key() << '\t' << it.value() << '\n';
    ts.flush();
    if (!f.commit())
        return false;
    m_dirty = false;
    return true;
}

void UserDictionary::learn(const QString &word, int weight)
{
    const QString w = word.trimmed();
    if (w.isEmpty() || w.size() > 48)
        return;
    // Do not learn things that are obviously not words.
    for (const QChar c : w) {
        if (c.isDigit() || c.isSpace() || c == QLatin1Char('@') || c == QLatin1Char('/'))
            return;
    }
    m_counts[w] += weight;
    m_dirty = true;
}

void UserDictionary::forget(const QString &word)
{
    if (m_counts.remove(word))
        m_dirty = true;
}

bool UserDictionary::contains(const QString &word) const
{
    return m_counts.value(word) >= promoteAfter;
}

QHash<QString, int> UserDictionary::entries() const
{
    QHash<QString, int> out;
    for (auto it = m_counts.cbegin(); it != m_counts.cend(); ++it) {
        if (it.value() >= promoteAfter)
            out.insert(it.key(), it.value());
    }
    return out;
}

int UserDictionary::frequencyForCount(int count)
{
    // 2 uses ~ a mid-frequency word, saturating towards common words.
    return qBound(1, int(120 + 25 * qLn(qMax(1, count))), 230);
}
