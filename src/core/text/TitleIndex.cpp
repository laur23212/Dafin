#include "core/text/TitleIndex.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#ifndef DAFIN_TITLE_INDEX_NO_RESOURCE
static void initTitleIndexResources()
{
    Q_INIT_RESOURCE(dafin_title_index);
}
#endif

namespace drift {

const TitleIndex &TitleIndex::instance()
{
    static const TitleIndex index = [] {
        TitleIndex t;
#ifndef DAFIN_TITLE_INDEX_NO_RESOURCE
        initTitleIndexResources();
#endif
        QFile file(QStringLiteral(":/title-index/title-index.json"));
        if (file.open(QIODevice::ReadOnly)) {
            QString error;
            if (!t.load(file.readAll(), &error))
                qWarning("title index: %s", qPrintable(error));
        }
        return t;
    }();
    return index;
}

bool TitleIndex::load(const QByteArray &json, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (!doc.isObject()) {
        if (error)
            *error = parseError.errorString();
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1String("dafin.title-index")) {
        if (error)
            *error = QStringLiteral("not a dafin.title-index file");
        return false;
    }
    m_categories.clear();
    m_categoryMap.clear();
    m_entries.clear();
    for (const QJsonValue &v : root.value(QStringLiteral("categories")).toArray()) {
        const QJsonObject c = v.toObject();
        const QString id = c.value(QStringLiteral("id")).toString();
        if (!id.isEmpty())
            m_categories.append({id, c.value(QStringLiteral("name")).toString(id)});
    }
    const QJsonObject map = root.value(QStringLiteral("categoryMap")).toObject();
    for (auto it = map.begin(); it != map.end(); ++it)
        m_categoryMap.insert(it.key(), it.value().toString());
    const QJsonObject titles = root.value(QStringLiteral("titles")).toObject();
    for (auto it = titles.begin(); it != titles.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        Entry e;
        e.category = o.value(QStringLiteral("category")).toString();
        for (const QJsonValue &t : o.value(QStringLiteral("tags")).toArray())
            e.tags.append(t.toString());
        m_entries.insert(it.key(), e);
    }
    return true;
}

bool TitleIndex::isCategory(const QString &categoryId) const
{
    for (const TitleIndexCategory &c : m_categories)
        if (c.id == categoryId)
            return true;
    return false;
}

QString TitleIndex::categoryFor(const QString &id, const QString &rawCategory) const
{
    const auto it = m_entries.constFind(id);
    if (it != m_entries.constEnd() && !it->category.isEmpty())
        return it->category;
    if (rawCategory.isEmpty())
        return {};
    QString mapped = m_categoryMap.value(rawCategory);
    if (mapped.isEmpty())
        mapped = m_categoryMap.value(rawCategory.toLower());
    if (mapped.isEmpty() && isCategory(rawCategory.toLower()))
        mapped = rawCategory.toLower();
    return mapped;
}

QStringList TitleIndex::tagsFor(const QString &id) const
{
    return m_entries.value(id).tags;
}

// ---------------------------------------------------------------------------------------------
// Search

namespace {

// Lower case, accents dropped (Romanian ă â î ș ț match a, i, s, t), British spellings folded.
QString fold(const QString &text)
{
    const QString decomposed = text.toLower().normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        if (c.category() == QChar::Mark_NonSpacing)
            continue;
        out.append(c);
    }
    out.replace(QLatin1String("colour"), QLatin1String("color"));
    out.replace(QLatin1String("grey"), QLatin1String("gray"));
    return out;
}

QStringList tokens(const QString &folded)
{
    static const QRegularExpression split(QStringLiteral("[^\\p{L}\\p{N}]+"));
    return folded.split(split, Qt::SkipEmptyParts);
}

const QSet<QString> &fillerWords()
{
    static const QSet<QString> words{
        QStringLiteral("a"),     QStringLiteral("an"),     QStringLiteral("the"),   QStringLiteral("and"),
        QStringLiteral("with"),  QStringLiteral("for"),    QStringLiteral("of"),    QStringLiteral("in"),
        QStringLiteral("on"),    QStringLiteral("to"),     QStringLiteral("text"),  QStringLiteral("texts"),
        QStringLiteral("title"), QStringLiteral("titles"), QStringLiteral("style"), QStringLiteral("styles"),
        QStringLiteral("effect"), QStringLiteral("effects"), QStringLiteral("font"), QStringLiteral("looking"),
        QStringLiteral("like"),  QStringLiteral("some"),
    };
    return words;
}

// "titles" also tries "title", "boxes" "box"; "glass" stays.
QStringList forms(const QString &word)
{
    QStringList out{word};
    if (word.size() > 3 && word.endsWith(QLatin1Char('s')) && !word.endsWith(QLatin1String("ss"))) {
        out << word.chopped(1);
        if (word.endsWith(QLatin1String("es")) && word.size() > 4)
            out << word.chopped(2);
    }
    return out;
}

// How well one query word is found among some words: 3 whole, 2 start of a word, 1 inside one
// (3+ letters only, so "a" or "in" do not match everything), 0 not found.
int wordHit(const QString &word, const QStringList &haystack)
{
    int best = 0;
    for (const QString &form : forms(word)) {
        for (const QString &w : haystack) {
            if (w == form)
                return 3;
            if (w.startsWith(form))
                best = qMax(best, 2);
            else if (best < 1 && form.size() >= 3 && w.contains(form))
                best = 1;
        }
    }
    return best;
}

} // namespace

QStringList titleQueryWords(const QString &query)
{
    const QStringList all = tokens(fold(query));
    QStringList kept;
    for (const QString &w : all)
        if (!fillerWords().contains(w))
            kept << w;
    return kept.isEmpty() ? all : kept;
}

int titleMatchScore(const QStringList &queryWords, const QString &name, const QStringList &tags, const QString &extra)
{
    if (queryWords.isEmpty())
        return 0;
    const QString foldedName = fold(name);
    const QStringList nameWords = tokens(foldedName);
    QStringList tagWords;
    for (const QString &t : tags) {
        const QString f = fold(t);
        tagWords << tokens(f);
        if (f.contains(QLatin1Char(' ')))
            tagWords << f; // a two-word tag ("wild west") also matches as one piece
    }
    const QStringList extraWords = tokens(fold(extra));

    int score = 0;
    bool allInName = true;
    for (const QString &word : queryWords) {
        const int inName = wordHit(word, nameWords);
        if (inName > 0) {
            score += inName == 3 ? 100 : inName == 2 ? 70 : 50;
            continue;
        }
        allInName = false;
        const int inTags = wordHit(word, tagWords);
        if (inTags > 0) {
            score += inTags == 3 ? 30 : inTags == 2 ? 20 : 12;
            continue;
        }
        const int inExtra = wordHit(word, extraWords);
        if (inExtra >= 2) { // descriptions are long: only whole words or word starts count
            score += inExtra == 3 ? 8 : 5;
            continue;
        }
        return 0; // every word must be found somewhere
    }
    if (allInName)
        score += 500;
    const QString phrase = queryWords.join(QLatin1Char(' '));
    const QString plainName = nameWords.join(QLatin1Char(' '));
    if (plainName == phrase)
        score += 2000; // the name is exactly what was typed
    else if (plainName.startsWith(phrase))
        score += 1200;
    else if (foldedName.contains(phrase))
        score += 1000;
    return score;
}

} // namespace drift
