#include "app/online/library/providers/PublicDomainProviders.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QUrlQuery>

#include <memory>

namespace dafin::assets {

namespace {

QString str(const QJsonObject &o, const char *key)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isArray())
        return v.toArray().isEmpty() ? QString() : v.toArray().at(0).toVariant().toString();
    return v.toVariant().toString();
}

const QUrl kCc0Url(QStringLiteral("https://creativecommons.org/publicdomain/zero/1.0/"));

QString credit(const QString &title, const QString &who, const QString &where, const QString &licence)
{
    QStringList parts{QStringLiteral("\"%1\"").arg(title)};
    if (!who.isEmpty())
        parts << who;
    parts << where;
    return QStringLiteral("%1 (%2)").arg(parts.join(QStringLiteral(", ")), licence);
}

QString apiKeyOr(const Credentials &c, const QString &fallback)
{
    const QString k = c.value(QStringLiteral("apiKey")).toString().trimmed();
    return k.isEmpty() ? fallback : k;
}

AuthField keyField(const QString &label, const QString &placeholder)
{
    AuthField f;
    f.id = QStringLiteral("apiKey");
    f.label = label;
    f.secret = true;
    f.optional = true;
    f.placeholder = placeholder;
    return f;
}

} // namespace

// ─── Met Museum ──────────────────────────────────────────────────────────────────────────────

ProviderInfo MetMuseumProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("met-museum");
    i.name = QStringLiteral("The Met");
    i.kinds = {AssetKind::Image};
    i.description = QObject::tr("The Metropolitan Museum of Art: pictures of public-domain works, free for any use.");
    i.license = QObject::tr("CC0 (public domain)");
    i.homepage = QUrl(QStringLiteral("https://www.metmuseum.org/art/collection"));
    i.attributionText = QObject::tr("The Metropolitan Museum of Art, Open Access (CC0)");
    i.attributionUrl = QUrl(QStringLiteral("https://www.metmuseum.org/about-the-met/policies-and-documents/open-access"));
    i.ownSection = true;
    i.filterIds = {QStringLiteral("commercial")};
    i.responseCacheSeconds = 3600;
    return i;
}

bool MetMuseumProvider::parseObject(const QJsonObject &o, AssetItem *out)
{
    const QString full = str(o, "primaryImage");
    if (!o.value(QStringLiteral("isPublicDomain")).toBool() || full.isEmpty())
        return false;
    AssetItem a;
    a.providerId = QStringLiteral("met-museum");
    a.id = str(o, "objectID");
    a.kind = AssetKind::Image;
    a.title = str(o, "title").simplified();
    a.author = str(o, "artistDisplayName");
    if (a.author.isEmpty())
        a.author = str(o, "culture");
    a.pageUrl = QUrl(str(o, "objectURL"));
    const QString small = str(o, "primaryImageSmall");
    a.thumbnailUrl = QUrl(small.isEmpty() ? full : small);
    a.downloadUrl = QUrl(full);
    a.license = QObject::tr("CC0 (public domain)");
    a.licenseUrl = kCc0Url;
    a.attribution = credit(a.title, a.author, QObject::tr("The Metropolitan Museum of Art"), QStringLiteral("CC0"));
    a.extra.insert(QStringLiteral("date"), str(o, "objectDate"));
    if (a.title.isEmpty())
        a.title = QObject::tr("Untitled");
    *out = a;
    return !a.id.isEmpty();
}

RequestHandle MetMuseumProvider::search(const SearchRequest &request, SearchCallback callback)
{
    // The first search address was retired on 1 October 2026; v1.1 pages with offset and limit.
    const int limit = qBound(1, request.pageSize, 40);
    const int offset = (qMax(1, request.page) - 1) * limit;
    QUrl url(QStringLiteral("https://collectionapi.metmuseum.org/public/collection/v1.1/search"));
    QUrlQuery q;
    const QString typed = request.query.trimmed().left(200);
    q.addQueryItem(QStringLiteral("q"), typed.isEmpty() ? QStringLiteral("*") : typed);
    if (typed.isEmpty())
        q.addQueryItem(QStringLiteral("isHighlight"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("hasImages"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("offset"), QString::number(offset));
    q.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    url.setQuery(q);

    auto first = std::make_shared<RequestHandle>();
    *first = getJson(makeRequest(url), [this, callback, first, offset, limit](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        const QJsonObject root = doc.object();
        const QJsonArray ids = root.value(QStringLiteral("objectIDs")).toArray();
        const int total = root.value(QStringLiteral("total")).toInt(-1);
        if (ids.isEmpty()) {
            SearchPage empty;
            empty.totalResults = total < 0 ? 0 : total;
            callback(empty, ProviderError::none());
            return;
        }
        // One record per id; the page is delivered when the last has answered, in the order asked.
        struct Gather
        {
            QList<AssetItem> items;
            QList<bool> have;
            int pending = 0;
            int total = -1;
            bool more = false;
            ProviderError failure;
        };
        auto g = std::make_shared<Gather>();
        g->items.resize(ids.size());
        g->have.fill(false, ids.size());
        g->pending = ids.size();
        g->total = total;
        g->more = total >= 0 && offset + limit < total;
        for (int n = 0; n < ids.size(); ++n) {
            const QUrl one(QStringLiteral("https://collectionapi.metmuseum.org/public/collection/v1/objects/%1")
                               .arg(ids.at(n).toInt()));
            getJson(makeRequest(one), [callback, g, n, first](const QJsonDocument &d, const ProviderError &e) {
                if (first->isCancelled())
                    return;
                AssetItem item;
                if (e.ok() && parseObject(d.object(), &item)) {
                    g->items[n] = item;
                    g->have[n] = true;
                } else if (!e.ok() && e.code != ProviderError::Code::NotFound) {
                    g->failure = e;
                }
                if (--g->pending > 0)
                    return;
                SearchPage page;
                for (int i = 0; i < g->items.size(); ++i) {
                    if (g->have[i])
                        page.items.append(g->items[i]);
                }
                if (page.items.isEmpty() && !g->failure.ok()) {
                    callback({}, g->failure);
                    return;
                }
                page.totalResults = g->total;
                page.hasMore = g->more;
                callback(page, ProviderError::none());
            });
        }
    });
    return *first;
}

// ─── Smithsonian Open Access ─────────────────────────────────────────────────────────────────

ProviderInfo SmithsonianProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("smithsonian");
    i.name = QStringLiteral("Smithsonian");
    i.kinds = {AssetKind::Image};
    i.description = QObject::tr("Smithsonian Open Access: millions of CC0 pictures from its museums, zoo and archives.");
    i.license = QObject::tr("CC0 (public domain)");
    i.homepage = QUrl(QStringLiteral("https://www.si.edu/openaccess"));
    i.signupUrl = QUrl(QStringLiteral("https://api.data.gov/signup/"));
    i.attributionText = QObject::tr("Smithsonian Open Access (CC0)");
    i.attributionUrl = QUrl(QStringLiteral("https://www.si.edu/openaccess"));
    i.accountUnlocksMore = true; // works with the shared demo key, slowly
    i.fields = {keyField(QObject::tr("api.data.gov key"), QStringLiteral("DEMO_KEY"))};
    i.accountHint = QObject::tr("Without a key Dafin uses the shared demo key, which allows only a few searches an hour. "
                                "A free key from api.data.gov removes that limit.");
    i.ownSection = true;
    i.filterIds = {QStringLiteral("commercial")};
    i.responseCacheSeconds = 3600;
    return i;
}

SearchPage SmithsonianProvider::parse(const QJsonDocument &doc, int start, int rows)
{
    SearchPage out;
    const QJsonObject response = doc.object().value(QStringLiteral("response")).toObject();
    for (const QJsonValue &v : response.value(QStringLiteral("rows")).toArray()) {
        const QJsonObject row = v.toObject();
        const QJsonObject d = row.value(QStringLiteral("content")).toObject()
                                  .value(QStringLiteral("descriptiveNonRepeating")).toObject();
        // The first picture that carries CC0 (an object may list several, or none the museum may share).
        QJsonObject media;
        for (const QJsonValue &m : d.value(QStringLiteral("online_media")).toObject().value(QStringLiteral("media")).toArray()) {
            const QJsonObject mo = m.toObject();
            if (str(mo, "type") == QLatin1String("Images")
                && mo.value(QStringLiteral("usage")).toObject().value(QStringLiteral("access")).toString() == QLatin1String("CC0")
                && !str(mo, "content").isEmpty()) {
                media = mo;
                break;
            }
        }
        if (media.isEmpty())
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("smithsonian");
        a.id = str(row, "id");
        a.kind = AssetKind::Image;
        a.title = (str(row, "title").isEmpty() ? str(d.value(QStringLiteral("title")).toObject(), "content") : str(row, "title")).simplified();
        a.author = str(d, "data_source");
        a.pageUrl = QUrl(str(d, "record_link"));
        const QString full = str(media, "content");
        a.downloadUrl = QUrl(full);
        const QString thumb = str(media, "thumbnail");
        a.thumbnailUrl = QUrl(thumb.isEmpty() ? full + QStringLiteral("&max=400") : thumb);
        a.license = QObject::tr("CC0 (public domain)");
        a.licenseUrl = kCc0Url;
        a.attribution = credit(a.title, QString(), a.author.isEmpty() ? QObject::tr("Smithsonian Institution") : a.author,
                               QStringLiteral("CC0"));
        if (!a.id.isEmpty())
            out.items.append(a);
    }
    const int count = response.value(QStringLiteral("rowCount")).toInt(-1);
    out.totalResults = count;
    out.hasMore = count >= 0 && start + rows < count;
    return out;
}

RequestHandle SmithsonianProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const int rows = qBound(1, request.pageSize, 50);
    const int start = (qMax(1, request.page) - 1) * rows;
    QString typed = request.query.trimmed().left(200);
    // Only objects with a picture; nothing typed = pictures of the museums' own highlights.
    const QString onlyImages = QStringLiteral("online_media_type:\"Images\"");
    const QString terms = typed.isEmpty() ? onlyImages : QStringLiteral("(%1) AND %2").arg(typed, onlyImages);
    QUrl url(QStringLiteral("https://api.si.edu/openaccess/api/v1.0/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), terms);
    q.addQueryItem(QStringLiteral("start"), QString::number(start));
    q.addQueryItem(QStringLiteral("rows"), QString::number(rows));
    q.addQueryItem(QStringLiteral("api_key"), apiKeyOr(credentials(), QStringLiteral("DEMO_KEY")));
    url.setQuery(q);
    return getJson(makeRequest(url), [callback, start, rows](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc, start, rows), ProviderError::none());
    });
}

// ─── Library of Congress ─────────────────────────────────────────────────────────────────────

ProviderInfo LibraryOfCongressProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("loc");
    i.name = QStringLiteral("Library of Congress");
    i.kinds = {AssetKind::Image};
    i.description = QObject::tr("Historic photographs from the Library of Congress. Only pictures it lists as free to reuse can be downloaded.");
    i.license = QObject::tr("Public domain / no known restrictions (per item)");
    i.homepage = QUrl(QStringLiteral("https://www.loc.gov/photos/"));
    i.attributionText = QObject::tr("Library of Congress");
    i.attributionUrl = QUrl(QStringLiteral("https://www.loc.gov/"));
    i.ownSection = true;
    i.filterIds = {QStringLiteral("commercial")};
    i.responseCacheSeconds = 3600;
    return i;
}

bool LibraryOfCongressProvider::rightsAreCleared(const QString &advisory)
{
    const QString a = advisory.toLower();
    return a.contains(QLatin1String("no known restrictions")) || a.contains(QLatin1String("public domain"))
           || a.contains(QLatin1String("no known copyright")) || a.contains(QLatin1String("free to use and reuse"));
}

SearchPage LibraryOfCongressProvider::parse(const QJsonDocument &doc)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    for (const QJsonValue &v : root.value(QStringLiteral("results")).toArray()) {
        const QJsonObject o = v.toObject();
        const QJsonArray images = o.value(QStringLiteral("image_url")).toArray();
        if (images.isEmpty() || o.value(QStringLiteral("access_restricted")).toBool())
            continue;
        QString itemUrl = str(o, "url");
        if (itemUrl.isEmpty())
            itemUrl = str(o, "id");
        itemUrl.replace(QLatin1String("http://"), QLatin1String("https://"));
        AssetItem a;
        a.providerId = QStringLiteral("loc");
        a.id = itemUrl.section(QLatin1Char('/'), -2, -2); // .../item/2017645977/ -> 2017645977
        if (a.id.isEmpty())
            a.id = itemUrl;
        a.kind = AssetKind::Image;
        a.title = str(o, "title").simplified();
        a.author = str(o, "contributor_names");
        a.pageUrl = QUrl(itemUrl);
        a.thumbnailUrl = QUrl(images.first().toString());
        a.downloadUrl = QUrl(images.last().toString()); // sizes run from small to large
        QStringList advisoryParts;
        const QJsonValue advisoryValue = o.value(QStringLiteral("rights_advisory"));
        if (advisoryValue.isArray()) {
            for (const QJsonValue &r : advisoryValue.toArray())
                advisoryParts << r.toString();
        } else {
            advisoryParts << advisoryValue.toString();
        }
        const QString advisory = advisoryParts.join(QLatin1Char(' '));
        const bool cleared = rightsAreCleared(advisory);
        a.license = cleared ? QObject::tr("No known restrictions (Library of Congress)")
                            : QObject::tr("Rights not cleared by the Library of Congress");
        a.licenseUrl = QUrl(QStringLiteral("https://www.loc.gov/free-to-use/"));
        a.downloadable = cleared;
        if (!cleared)
            a.downloadBlockedReason = QObject::tr("The Library of Congress does not list this picture as free to reuse. "
                                                  "Open its page to read the rights advisory.");
        a.attribution = credit(a.title, a.author, QObject::tr("Library of Congress"), QObject::tr("no known restrictions"));
        if (!a.title.isEmpty() && a.thumbnailUrl.isValid())
            out.items.append(a);
    }
    const QJsonObject pagination = root.value(QStringLiteral("pagination")).toObject();
    out.hasMore = !pagination.value(QStringLiteral("next")).isNull() && !str(pagination, "next").isEmpty();
    out.totalResults = pagination.value(QStringLiteral("total")).toInt(-1);
    return out;
}

RequestHandle LibraryOfCongressProvider::search(const SearchRequest &request, SearchCallback callback)
{
    QUrl url(QStringLiteral("https://www.loc.gov/photos/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("fo"), QStringLiteral("json"));
    const QString typed = request.query.trimmed().left(200);
    q.addQueryItem(QStringLiteral("q"), typed.isEmpty() ? QStringLiteral("landscape") : typed);
    q.addQueryItem(QStringLiteral("c"), QString::number(qBound(1, request.pageSize, 50)));
    q.addQueryItem(QStringLiteral("sp"), QString::number(qMax(1, request.page)));
    q.addQueryItem(QStringLiteral("at"), QStringLiteral("results,pagination"));
    url.setQuery(q);
    return getJson(makeRequest(url), [callback](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc), ProviderError::none());
    });
}

// ─── Europeana ───────────────────────────────────────────────────────────────────────────────

ProviderInfo EuropeanaProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("europeana");
    i.name = QStringLiteral("Europeana");
    i.kinds = {AssetKind::Video, AssetKind::Image, AssetKind::Music};
    i.description = QObject::tr("Europe's archives and museums: pictures, films and sound under open licences (public domain, CC0, CC BY).");
    i.license = QObject::tr("Open licence per item (public domain, CC0, CC BY, CC BY-SA)");
    i.homepage = QUrl(QStringLiteral("https://www.europeana.eu/"));
    i.signupUrl = QUrl(QStringLiteral("https://www.europeana.eu/account/api-keys"));
    i.attributionText = QObject::tr("Via Europeana");
    i.attributionUrl = QUrl(QStringLiteral("https://www.europeana.eu/"));
    i.accountUnlocksMore = true;
    i.fields = {keyField(QObject::tr("Europeana API key"), QStringLiteral("api2demo"))};
    i.accountHint = QObject::tr("Without a key Dafin uses Europeana's public demo key, which is rate limited. "
                                "A free key from europeana.eu removes that limit.");
    i.ownSection = true;
    i.responseCacheSeconds = 3600;
    return i;
}

QString EuropeanaProvider::licenseName(const QString &rightsUrl)
{
    const QString r = rightsUrl.toLower();
    if (r.contains(QLatin1String("publicdomain/mark")))
        return QObject::tr("Public Domain Mark");
    if (r.contains(QLatin1String("publicdomain/zero")))
        return QStringLiteral("CC0");
    const auto cc = [&](const char *kind, const QString &name) -> QString {
        const int at = r.indexOf(QStringLiteral("/licenses/%1/").arg(QLatin1String(kind)));
        if (at < 0)
            return {};
        const QString version = r.mid(at + 11 + int(qstrlen(kind))).section(QLatin1Char('/'), 0, 0);
        return version.isEmpty() ? name : name + QLatin1Char(' ') + version;
    };
    if (r.contains(QLatin1String("/licenses/by-sa/")))
        return cc("by-sa", QStringLiteral("CC BY-SA"));
    if (r.contains(QLatin1String("/licenses/by/")))
        return cc("by", QStringLiteral("CC BY"));
    return {}; // anything with NC, ND or "rights reserved" is not offered
}

SearchPage EuropeanaProvider::parse(const QJsonDocument &doc, AssetKind wanted, int start, int rows)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    static const QStringList mediaSuffixes{QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
                                           QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("webp"),
                                           QStringLiteral("gif"), QStringLiteral("mp4"), QStringLiteral("webm"),
                                           QStringLiteral("mov"), QStringLiteral("m4v"), QStringLiteral("mp3"),
                                           QStringLiteral("wav"), QStringLiteral("ogg"), QStringLiteral("flac"),
                                           QStringLiteral("m4a")};
    for (const QJsonValue &v : root.value(QStringLiteral("items")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString type = str(o, "type");
        const AssetKind kind = type == QLatin1String("VIDEO") ? AssetKind::Video
                               : type == QLatin1String("SOUND") ? AssetKind::Music : AssetKind::Image;
        if (kind != wanted)
            continue;
        const QString licence = licenseName(str(o, "rights"));
        if (licence.isEmpty())
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("europeana");
        a.id = str(o, "id");
        a.kind = kind;
        a.title = str(o, "title").simplified();
        a.author = str(o, "dcCreator");
        const QString provider = str(o, "dataProvider");
        a.pageUrl = QUrl(str(o, "guid"));
        a.thumbnailUrl = QUrl(str(o, "edmPreview"));
        const QString file = str(o, "edmIsShownBy");
        a.downloadUrl = QUrl(file);
        a.license = licence;
        a.licenseUrl = QUrl(str(o, "rights"));
        a.attribution = credit(a.title, a.author, provider.isEmpty() ? QStringLiteral("Europeana") : provider + QStringLiteral(", Europeana"), licence);
        // Some holders point at a viewer page rather than a file; those cannot be downloaded here.
        const QString suffix = QFileInfo(QUrl(file).path()).suffix().toLower();
        if (file.isEmpty() || (kind != AssetKind::Image && !mediaSuffixes.contains(suffix))) {
            a.downloadable = false;
            a.downloadBlockedReason = QObject::tr("The institution shows this item on its own page. Open it there.");
        }
        if (!a.id.isEmpty() && !a.title.isEmpty())
            out.items.append(a);
    }
    const int total = root.value(QStringLiteral("totalResults")).toInt(-1);
    out.totalResults = total;
    out.hasMore = total >= 0 && start - 1 + rows < total;
    return out;
}

RequestHandle EuropeanaProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const AssetKind kind = request.kind == AssetKind::Video || request.kind == AssetKind::Music ? request.kind : AssetKind::Image;
    const int rows = qBound(1, request.pageSize, 50);
    const int start = (qMax(1, request.page) - 1) * rows + 1; // Europeana counts from 1
    QUrl url(QStringLiteral("https://api.europeana.eu/record/v2/search.json"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("wskey"), apiKeyOr(credentials(), QStringLiteral("api2demo")));
    const QString typed = request.query.trimmed().left(200);
    q.addQueryItem(QStringLiteral("query"), typed.isEmpty() ? QStringLiteral("*") : typed);
    q.addQueryItem(QStringLiteral("qf"), QStringLiteral("TYPE:") + (kind == AssetKind::Video ? QStringLiteral("VIDEO")
                                                                   : kind == AssetKind::Music ? QStringLiteral("SOUND")
                                                                                              : QStringLiteral("IMAGE")));
    q.addQueryItem(QStringLiteral("reusability"), QStringLiteral("open"));
    q.addQueryItem(QStringLiteral("media"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("profile"), QStringLiteral("standard"));
    q.addQueryItem(QStringLiteral("rows"), QString::number(rows));
    q.addQueryItem(QStringLiteral("start"), QString::number(start));
    url.setQuery(q);
    return getJson(makeRequest(url), [callback, kind, start, rows](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        if (doc.object().contains(QStringLiteral("success")) && !doc.object().value(QStringLiteral("success")).toBool()) {
            callback({}, ProviderError::make(ProviderError::Code::AuthExpired,
                                             QObject::tr("Europeana did not accept the API key. Check it in Settings > Asset Providers.")));
            return;
        }
        callback(parse(doc, kind, start, rows), ProviderError::none());
    });
}

// ─── Cleveland Museum of Art ─────────────────────────────────────────────────────────────────

ProviderInfo ClevelandMuseumProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("cleveland-art");
    i.name = QStringLiteral("Cleveland Museum of Art");
    i.kinds = {AssetKind::Image};
    i.description = QObject::tr("The Cleveland Museum of Art's Open Access collection: CC0 pictures of its works.");
    i.license = QObject::tr("CC0 (public domain)");
    i.homepage = QUrl(QStringLiteral("https://www.clevelandart.org/art/collection/search"));
    i.attributionText = QObject::tr("Cleveland Museum of Art, Open Access (CC0)");
    i.attributionUrl = QUrl(QStringLiteral("https://www.clevelandart.org/open-access"));
    i.ownSection = true;
    i.filterIds = {QStringLiteral("commercial")};
    i.responseCacheSeconds = 3600;
    return i;
}

SearchPage ClevelandMuseumProvider::parse(const QJsonDocument &doc, int skip, int limit)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    for (const QJsonValue &v : root.value(QStringLiteral("data")).toArray()) {
        const QJsonObject o = v.toObject();
        if (str(o, "share_license_status") != QLatin1String("CC0"))
            continue;
        const QJsonObject images = o.value(QStringLiteral("images")).toObject();
        const QString web = str(images.value(QStringLiteral("web")).toObject(), "url");
        QString full = str(images.value(QStringLiteral("print")).toObject(), "url");
        if (full.isEmpty())
            full = str(images.value(QStringLiteral("full")).toObject(), "url");
        if (full.isEmpty())
            full = web;
        if (web.isEmpty() && full.isEmpty())
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("cleveland-art");
        a.id = str(o, "id");
        a.kind = AssetKind::Image;
        a.title = str(o, "title").simplified();
        const QJsonArray creators = o.value(QStringLiteral("creators")).toArray();
        a.author = creators.isEmpty() ? QString() : str(creators.first().toObject(), "description");
        a.pageUrl = QUrl(str(o, "url"));
        a.thumbnailUrl = QUrl(web.isEmpty() ? full : web);
        a.downloadUrl = QUrl(full);
        a.license = QObject::tr("CC0 (public domain)");
        a.licenseUrl = kCc0Url;
        a.attribution = credit(a.title, a.author, QObject::tr("Cleveland Museum of Art"), QStringLiteral("CC0"));
        if (!a.id.isEmpty())
            out.items.append(a);
    }
    const int total = root.value(QStringLiteral("info")).toObject().value(QStringLiteral("total")).toInt(-1);
    out.totalResults = total;
    out.hasMore = total >= 0 && skip + limit < total;
    return out;
}

RequestHandle ClevelandMuseumProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const int limit = qBound(1, request.pageSize, 50);
    const int skip = (qMax(1, request.page) - 1) * limit;
    QUrl url(QStringLiteral("https://openaccess-api.clevelandart.org/api/artworks/"));
    QUrlQuery q;
    const QString typed = request.query.trimmed().left(200);
    if (!typed.isEmpty())
        q.addQueryItem(QStringLiteral("q"), typed);
    q.addQueryItem(QStringLiteral("has_image"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("cc0"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    q.addQueryItem(QStringLiteral("skip"), QString::number(skip));
    url.setQuery(q);
    return getJson(makeRequest(url), [callback, skip, limit](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc, skip, limit), ProviderError::none());
    });
}

// ─── Art Institute of Chicago ────────────────────────────────────────────────────────────────

ProviderInfo ArtInstituteChicagoProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("artic");
    i.name = QStringLiteral("Art Institute of Chicago");
    i.kinds = {AssetKind::Image};
    i.description = QObject::tr("Public-domain works from the Art Institute of Chicago, free for any use (CC0).");
    i.license = QObject::tr("CC0 (public domain)");
    i.homepage = QUrl(QStringLiteral("https://www.artic.edu/collection"));
    i.attributionText = QObject::tr("Art Institute of Chicago, public domain (CC0)");
    i.attributionUrl = QUrl(QStringLiteral("https://www.artic.edu/open-access/public-api"));
    i.ownSection = true;
    i.filterIds = {QStringLiteral("commercial")};
    i.responseCacheSeconds = 3600;
    return i;
}

SearchPage ArtInstituteChicagoProvider::parse(const QJsonDocument &doc)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    QString iiif = str(root.value(QStringLiteral("config")).toObject(), "iiif_url");
    if (iiif.isEmpty())
        iiif = QStringLiteral("https://www.artic.edu/iiif/2");
    for (const QJsonValue &v : root.value(QStringLiteral("data")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString image = str(o, "image_id");
        if (image.isEmpty() || (o.contains(QStringLiteral("is_public_domain")) && !o.value(QStringLiteral("is_public_domain")).toBool()))
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("artic");
        a.id = str(o, "id");
        a.kind = AssetKind::Image;
        a.title = str(o, "title").simplified();
        a.author = str(o, "artist_display").section(QLatin1Char('\n'), 0, 0).simplified();
        a.pageUrl = QUrl(QStringLiteral("https://www.artic.edu/artworks/") + a.id);
        a.thumbnailUrl = QUrl(QStringLiteral("%1/%2/full/400,/0/default.jpg").arg(iiif, image));
        a.downloadUrl = QUrl(QStringLiteral("%1/%2/full/1686,/0/default.jpg").arg(iiif, image));
        a.license = QObject::tr("CC0 (public domain)");
        a.licenseUrl = kCc0Url;
        a.attribution = credit(a.title, a.author, QObject::tr("Art Institute of Chicago"), QStringLiteral("CC0"));
        if (!a.id.isEmpty())
            out.items.append(a);
    }
    const QJsonObject pagination = root.value(QStringLiteral("pagination")).toObject();
    out.totalResults = pagination.value(QStringLiteral("total")).toInt(-1);
    out.hasMore = pagination.value(QStringLiteral("current_page")).toInt() < pagination.value(QStringLiteral("total_pages")).toInt();
    return out;
}

RequestHandle ArtInstituteChicagoProvider::search(const SearchRequest &request, SearchCallback callback)
{
    QUrl url(QStringLiteral("https://api.artic.edu/api/v1/artworks/search"));
    QUrlQuery q;
    const QString typed = request.query.trimmed().left(200);
    q.addQueryItem(QStringLiteral("q"), typed.isEmpty() ? QStringLiteral("painting") : typed);
    q.addQueryItem(QStringLiteral("query[term][is_public_domain]"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("fields"), QStringLiteral("id,title,artist_display,image_id,is_public_domain"));
    q.addQueryItem(QStringLiteral("limit"), QString::number(qBound(1, request.pageSize, 40)));
    q.addQueryItem(QStringLiteral("page"), QString::number(qMax(1, request.page)));
    url.setQuery(q);
    return getJson(makeRequest(url), [callback](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc), ProviderError::none());
    });
}

} // namespace dafin::assets
