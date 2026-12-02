#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace drift {

// Dafin: the Titles panel's categories and hidden search tags (presets/title-index.json, built by
// tools/titles/build_title_index.py). One entry per built-in title (text style, Drift text pack or
// Scene Title): its panel category and tags (colours, font look, motion, mood, use, synonyms).
// The tags are never shown; search uses them after the title's name.
struct TitleIndexCategory
{
    QString id;
    QString name;
};

class TitleIndex
{
public:
    // The bundled index (":/title-index/title-index.json"), loaded once.
    static const TitleIndex &instance();

    bool load(const QByteArray &json, QString *error = nullptr);

    const QList<TitleIndexCategory> &categories() const { return m_categories; }
    bool contains(const QString &id) const { return m_entries.contains(id); }
    int size() const { return int(m_entries.size()); }
    bool isCategory(const QString &categoryId) const;

    // The title's panel category: its own entry, else its own "category" field through the index's
    // categoryMap (a title installed later still lands somewhere), else empty.
    QString categoryFor(const QString &id, const QString &rawCategory = {}) const;
    QStringList tagsFor(const QString &id) const;

private:
    struct Entry
    {
        QString category;
        QStringList tags;
    };
    QList<TitleIndexCategory> m_categories;
    QHash<QString, QString> m_categoryMap;
    QHash<QString, Entry> m_entries;
};

// Search: the query is split into words (filler words like "text", "title" or "the" are dropped
// unless nothing else is left); every word must be found in the name, a tag or the extra text
// (a description), whole or as the start of a word, or inside one when it has 3+ letters.
// Returns 0 when the title does not match, else a score where a match in the name always beats
// one that needs the tags: the whole query in the name first, then every word in the name, then
// the rest by how well each word matched.
QStringList titleQueryWords(const QString &query);
int titleMatchScore(const QStringList &queryWords, const QString &name, const QStringList &tags,
                    const QString &extra = {});
inline int titleMatchScore(const QString &query, const QString &name, const QStringList &tags,
                           const QString &extra = {})
{
    return titleMatchScore(titleQueryWords(query), name, tags, extra);
}

} // namespace drift
