#include "app/online/library/providers/DafinLibraryProvider.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSettings>

namespace dafin::assets {

DafinLibraryProvider::DafinLibraryProvider(ProviderContext *context, QUrl remoteIndex)
    : AssetProvider(context)
    , m_remoteIndex(std::move(remoteIndex))
{
}

QUrl DafinLibraryProvider::defaultRemoteIndex()
{
    // Overridable for testing a library branch: Settings key AssetProviders/dafinLibraryIndex.
    const QString custom = QSettings().value(QStringLiteral("AssetProviders/dafinLibraryIndex")).toString();
    if (!custom.isEmpty())
        return QUrl(custom);
    return QUrl(QStringLiteral("https://raw.githubusercontent.com/laur23212/Dafin/dafin-edition/asset-library/index.json"));
}

ProviderInfo DafinLibraryProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("dafin");
    i.name = QStringLiteral("Dafin Open Library");
    i.kinds = {AssetKind::Sticker, AssetKind::Title};
    i.description = QObject::tr("Animated stickers and title templates that come with Dafin (CC0 and Apache-2.0).");
    i.license = QObject::tr("Per item (CC0 1.0 or Apache-2.0)");
    i.homepage = QUrl(QStringLiteral("https://github.com/laur23212/Dafin"));
    i.requiresAccount = false;
    i.responseCacheSeconds = 3600;
    return i;
}

// The ChatGPT batches are named chatgpt-<group>-<name>; the first stickers have no group.
QString DafinLibraryProvider::categoryForId(const QString &id)
{
    static const QHash<QString, QString> groups = {
        {QStringLiteral("arrow"), QStringLiteral("arrows")},
        {QStringLiteral("circle"), QStringLiteral("circles")},
        {QStringLiteral("x"), QStringLiteral("marks")},
        {QStringLiteral("pointer"), QStringLiteral("pointers")},
        {QStringLiteral("underline"), QStringLiteral("underlines")},
        {QStringLiteral("emphasis"), QStringLiteral("emphasis")},
        {QStringLiteral("interface"), QStringLiteral("interface")},
        {QStringLiteral("social"), QStringLiteral("social")},
        {QStringLiteral("weather"), QStringLiteral("weather")},
    };
    if (id.startsWith(QLatin1String("chatgpt-"))) {
        const QString group = id.section(QLatin1Char('-'), 1, 1);
        if (groups.contains(group))
            return groups.value(group);
    }
    return QStringLiteral("classics");
}

bool DafinLibraryProvider::isBundledRequest(const SearchRequest &request)
{
    return request.category == QLatin1String("bundled") || request.category.startsWith(QLatin1String("bundled/"));
}

namespace {

// A list of words written either as a JSON array or as one string (space or comma separated).
QStringList wordList(const QJsonValue &v)
{
    QStringList out;
    const auto add = [&out](const QString &s) {
        const QString w = s.trimmed();
        if (!w.isEmpty())
            out.append(w);
    };
    if (v.isArray()) {
        for (const QJsonValue &e : v.toArray())
            add(e.toString());
    } else if (v.isString()) {
        for (const QString &w : v.toString().split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts))
            add(w);
    }
    return out;
}

} // namespace

QList<AssetItem> DafinLibraryProvider::parseIndex(const QJsonDocument &doc, const QUrl &base)
{
    QList<AssetItem> out;
    for (const QJsonValue &v : doc.object().value(QStringLiteral("items")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString file = o.value(QStringLiteral("file")).toString();
        bool ok = false;
        const AssetKind kind = kindFromString(o.value(QStringLiteral("kind")).toString(), &ok);
        if (file.isEmpty() || !ok || o.value(QStringLiteral("id")).toString().isEmpty())
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("dafin");
        a.id = o.value(QStringLiteral("id")).toString();
        a.kind = kind;
        a.title = o.value(QStringLiteral("title")).toString(a.id);
        a.author = o.value(QStringLiteral("author")).toString(QStringLiteral("Dafin"));
        a.authorUrl = QUrl(o.value(QStringLiteral("authorUrl")).toString());
        a.pageUrl = QUrl(o.value(QStringLiteral("page")).toString());
        a.downloadUrl = base.resolved(QUrl(file));
        a.previewUrl = a.downloadUrl; // Lottie files are small: the preview is the file itself
        const QString thumb = o.value(QStringLiteral("thumbnail")).toString();
        if (!thumb.isEmpty())
            a.thumbnailUrl = base.resolved(QUrl(thumb));
        a.license = o.value(QStringLiteral("license")).toString(QStringLiteral("CC0 1.0"));
        a.licenseUrl = QUrl(o.value(QStringLiteral("licenseUrl")).toString());
        a.attribution = a.license.startsWith(QLatin1String("CC0"))
                            ? QString()
                            : QObject::tr("\"%1\" by %2, %3").arg(a.title, a.author, a.license);
        a.durationSeconds = o.value(QStringLiteral("duration")).toDouble();
        // "tags" is one string ("love heart") or a list (["love", "heart", "first date"]: an entry
        // may hold a phrase); either way it is kept as one searchable string.
        const QJsonValue tagsValue = o.value(QStringLiteral("tags"));
        QString tags;
        if (tagsValue.isArray()) {
            QStringList parts;
            for (const QJsonValue &t : tagsValue.toArray()) {
                const QString s = t.toString().trimmed();
                if (!s.isEmpty())
                    parts.append(s);
            }
            tags = parts.join(QLatin1Char(' '));
        } else {
            tags = tagsValue.toString();
        }
        a.extra.insert(QStringLiteral("tags"), tags);
        a.extra.insert(QStringLiteral("editableText"), o.value(QStringLiteral("editableText")).toBool());
        // One main category (what the old single "category" meant) plus any others the item also
        // belongs to: "category" and/or "categories" (a list, or one string). The main one is
        // "category", else the first of "categories", else the one taken from the id. An item
        // shows under every category it lists.
        const QStringList listed = wordList(o.value(QStringLiteral("categories")));
        const QString primary = o.value(QStringLiteral("category")).toString().trimmed();
        QStringList all;
        const auto addCategory = [&all](const QString &c) {
            if (!c.isEmpty() && !all.contains(c))
                all.append(c);
        };
        addCategory(!primary.isEmpty() ? primary : (!listed.isEmpty() ? listed.first() : categoryForId(a.id)));
        for (const QString &c : listed)
            addCategory(c);
        a.extra.insert(QStringLiteral("category"), all.first());
        a.extra.insert(QStringLiteral("categories"), all);
        out.append(a);
    }
    return out;
}

bool DafinLibraryProvider::itemInCategory(const AssetItem &item, const QString &category)
{
    const QStringList all = item.extra.value(QStringLiteral("categories")).toStringList();
    if (!all.isEmpty())
        return all.contains(category);
    return item.extra.value(QStringLiteral("category")).toString() == category;
}

SearchPage DafinLibraryProvider::filter(const QList<AssetItem> &all, const SearchRequest &request)
{
    const QStringList words = request.query.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    // "bundled/<category>" (the Dafin section of Stickers) narrows to one group; any other
    // category string is not ours and is ignored, as before.
    const QString category = isBundledRequest(request) ? request.category.section(QLatin1Char('/'), 1, 1) : QString();
    QList<AssetItem> matching;
    for (const AssetItem &a : all) {
        if (a.kind != request.kind)
            continue;
        if (!category.isEmpty() && !itemInCategory(a, category))
            continue;
        const QString hay = (a.title + QLatin1Char(' ') + a.extra.value(QStringLiteral("tags")).toString()
                             + QLatin1Char(' ') + a.author).toLower();
        bool ok = true;
        for (const QString &w : words)
            ok = ok && hay.contains(w);
        if (ok)
            matching.append(a);
    }
    SearchPage page;
    const int size = qMax(1, request.pageSize);
    const int from = (qMax(1, request.page) - 1) * size;
    page.items = matching.mid(from, size);
    page.hasMore = from + size < matching.size();
    page.totalResults = int(matching.size());
    return page;
}

void DafinLibraryProvider::loadBundled()
{
    if (m_bundled.isEmpty()) {
        QFile f(QStringLiteral(":/asset-library/index.json"));
        if (f.open(QIODevice::ReadOnly))
            m_bundled = parseIndex(QJsonDocument::fromJson(f.readAll()), bundledIndex());
    }
    if (m_items.isEmpty())
        m_items = m_bundled;
}

void DafinLibraryProvider::ensureIndex(std::function<void()> then)
{
    if (m_loadedAt.isValid() && m_loadedAt.secsTo(QDateTime::currentDateTimeUtc()) < 3600) {
        then();
        return;
    }
    m_waiting.append(std::move(then));
    if (m_waiting.size() > 1)
        return; // a fetch is already running
    loadBundled(); // offline-first: the bundled copy answers even if the fetch fails

    QNetworkReply *reply = context()->network()->get(makeRequest(m_remoteIndex));
    QObject::connect(reply, &QNetworkReply::finished, reply, [this, reply]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            const QList<AssetItem> remote = parseIndex(QJsonDocument::fromJson(reply->readAll()), m_remoteIndex);
            if (!remote.isEmpty())
                m_items = remote; // the published index supersedes the bundled one
        }
        m_loadedAt = QDateTime::currentDateTimeUtc();
        const auto waiting = std::exchange(m_waiting, {});
        for (const auto &fn : waiting)
            fn();
    });
}

RequestHandle DafinLibraryProvider::search(const SearchRequest &request, SearchCallback callback)
{
    RequestHandle handle;
    const auto cancelled = handle.flag();
    // Dafin section of Stickers: the copy inside the app only. No fetch of the published index
    // when the tab opens (that is the Online section's job), and every file is a resource, so
    // previews need no network either.
    if (isBundledRequest(request)) {
        loadBundled();
        callback(filter(m_bundled, request), ProviderError::none());
        return handle;
    }
    ensureIndex([this, request, callback, cancelled]() {
        if (*cancelled)
            return;
        callback(filter(m_items, request), ProviderError::none());
    });
    return handle;
}

} // namespace dafin::assets
