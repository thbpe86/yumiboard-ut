#pragma once

#include <QHash>
#include <QString>

// Words learned from the user, one file per language:
//   <dataDir>/userdict/<lang>.txt   lines: "word<TAB>count"
//
// Learning appends to an in-memory table; save() rewrites the file
// (Engine calls it on a timer and on shutdown, never per keystroke).
class UserDictionary
{
public:
    void load(const QString &path);
    bool save();
    bool isDirty() const { return m_dirty; }
    QString path() const { return m_path; }

    // A word must be typed `promoteAfter` times before it is suggested.
    void learn(const QString &word, int weight = 1);
    void forget(const QString &word);
    bool contains(const QString &word) const;
    int count(const QString &word) const { return m_counts.value(word); }

    // Only words that have been promoted.
    QHash<QString, int> entries() const;

    // Map a usage count onto the 1..255 dictionary frequency scale.
    static int frequencyForCount(int count);

    static constexpr int promoteAfter = 2;

private:
    QString m_path;
    QHash<QString, int> m_counts;
    bool m_dirty = false;
};
