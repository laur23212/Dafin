#include "app/online/library/providers/ArchiveProviders.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrlQuery>

#include <algorithm>
#include <climits>

namespace dafin::assets {

namespace {

QString str(const QJsonObject &o, const char *key)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isArray()) { // Internet Archive gives one creator or a list of them
        QStringList parts;
        for (const QJsonValue &e : v.toArray())
            parts.append(e.toVariant().toString());
        return parts.join(QStringLiteral(", "));
    }
    return v.toVariant().toString();
}

QString kindNoun(AssetKind kind)
{
    return kind == AssetKind::Image ? QObject::tr("photos") : QObject::tr("videos");
}

} // namespace

// ─── Wikimedia Commons ───────────────────────────────────────────────────────────────────────

ProviderInfo WikimediaCommonsProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("wikimedia");
    i.name = QStringLiteral("Wikimedia Commons");
    i.kinds = {AssetKind::Video, AssetKind::Image};
    i.description = QObject::tr("Millions of freely licensed videos and photos. Credit the author as the licence asks.");
    i.license = QObject::tr("Free licences (per file: CC BY, CC BY-SA, CC0, public domain)");
    i.homepage = QUrl(QStringLiteral("https://commons.wikimedia.org/"));
    i.attributionText = QObject::tr("From Wikimedia Commons");
    i.attributionUrl = QUrl(QStringLiteral("https://commons.wikimedia.org/"));
    i.ownSection = true;
    i.filterIds = {QStringLiteral("commercial")}; // every Commons licence allows it
    i.responseCacheSeconds = 3600;
    return i;
}

QUrl WikimediaCommonsProvider::transcodeUrl(const QUrl &original, int height)
{
    // https://upload.wikimedia.org/wikipedia/commons/a/ab/F.webm
    //   -> https://upload.wikimedia.org/wikipedia/commons/transcoded/a/ab/F.webm/F.webm.480p.vp9.webm
    const QString path = original.path();
    const QString marker = QStringLiteral("/wikipedia/commons/");
    const int at = path.indexOf(marker);
    if (at < 0)
        return {};
    const QString rest = path.mid(at + marker.size()); // a/ab/F.webm
    const QString name = rest.section(QLatin1Char('/'), -1);
    QUrl url(original);
    url.setPath(path.left(at) + marker + QStringLiteral("transcoded/") + rest + QLatin1Char('/') + name
                + QStringLiteral(".%1p.vp9.webm").arg(height));
    return url;
}

SearchPage WikimediaCommonsProvider::parse(const QJsonDocument &doc, AssetKind kind)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    QJsonArray pages = root.value(QStringLiteral("query")).toObject().value(QStringLiteral("pages")).toArray();
    // formatversion=2 lists pages in no particular order; "index" is the search rank.
    QList<QJsonObject> ranked;
    for (const QJsonValue &v : pages)
        ranked.append(v.toObject());
    std::stable_sort(ranked.begin(), ranked.end(), [](const QJsonObject &a, const QJsonObject &b) {
        return a.value(QStringLiteral("index")).toInt() < b.value(QStringLiteral("index")).toInt();
    });
    for (const QJsonObject &page : ranked) {
        const QJsonObject info = page.value(QStringLiteral("imageinfo")).toArray().at(0).toObject();
        const QString mime = str(info, "mime");
        const bool video = mime.startsWith(QLatin1String("video/")) || mime == QLatin1String("application/ogg");
        const bool picture = mime == QLatin1String("image/jpeg") || mime == QLatin1String("image/png")
                             || mime == QLatin1String("image/webp");
        if ((kind == AssetKind::Video && !video) || (kind == AssetKind::Image && !picture))
            continue;
        const QString file = str(info, "url");
        if (file.isEmpty())
            continue;
        const QJsonObject meta = info.value(QStringLiteral("extmetadata")).toObject();
        auto metaValue = [&meta](const char *key) {
            return util::stripHtml(meta.value(QLatin1String(key)).toObject().value(QStringLiteral("value")).toVariant().toString());
        };
        AssetItem a;
        a.providerId = QStringLiteral("wikimedia");
        a.id = QString::number(page.value(QStringLiteral("pageid")).toInteger());
        a.kind = kind;
        QString title = str(page, "title");
        title.remove(QRegularExpression(QStringLiteral("^File:")));
        a.title = QFileInfo(title).completeBaseName().replace(QLatin1Char('_'), QLatin1Char(' ')).simplified();
        a.author = metaValue("Artist");
        a.pageUrl = QUrl(str(info, "descriptionurl"));
        a.thumbnailUrl = QUrl(str(info, "thumburl"));
        a.downloadUrl = QUrl(file);
        if (kind == AssetKind::Video)
            a.previewUrl = transcodeUrl(a.downloadUrl, 480);
        a.width = info.value(QStringLiteral("width")).toInt();
        a.height = info.value(QStringLiteral("height")).toInt();
        a.durationSeconds = info.value(QStringLiteral("duration")).toDouble();
        a.license = metaValue("LicenseShortName");
        if (a.license.isEmpty())
            a.license = QObject::tr("See the file page");
        a.licenseUrl = QUrl(metaValue("LicenseUrl"));
        a.attribution = a.author.isEmpty()
                            ? QObject::tr("\"%1\", Wikimedia Commons, %2").arg(a.title, a.license)
                            : QObject::tr("\"%1\" by %2, Wikimedia Commons, %3").arg(a.title, a.author, a.license);
        a.extra.insert(QStringLiteral("bytes"), info.value(QStringLiteral("size")).toInteger());
        out.items.append(a);
    }
    out.hasMore = root.value(QStringLiteral("continue")).toObject().contains(QStringLiteral("gsroffset"));
    return out;
}

RequestHandle WikimediaCommonsProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const AssetKind kind = request.kind == AssetKind::Image ? AssetKind::Image : AssetKind::Video;
    const int limit = qBound(1, request.pageSize, 50);
    QString terms = request.query.trimmed().left(200);
    // Nothing typed: the community's featured pictures / videos rather than an arbitrary list.
    if (terms.isEmpty())
        terms = kind == AssetKind::Image ? QStringLiteral("incategory:Featured_pictures_on_Wikimedia_Commons")
                                         : QStringLiteral("incategory:Featured_videos");
    terms += kind == AssetKind::Image ? QStringLiteral(" filetype:bitmap") : QStringLiteral(" filetype:video");
    QUrl url(QStringLiteral("https://commons.wikimedia.org/w/api.php"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("action"), QStringLiteral("query"));
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    q.addQueryItem(QStringLiteral("formatversion"), QStringLiteral("2"));
    q.addQueryItem(QStringLiteral("generator"), QStringLiteral("search"));
    q.addQueryItem(QStringLiteral("gsrnamespace"), QStringLiteral("6")); // File:
    q.addQueryItem(QStringLiteral("gsrsearch"), terms);
    q.addQueryItem(QStringLiteral("gsrlimit"), QString::number(limit));
    q.addQueryItem(QStringLiteral("gsroffset"), QString::number((qMax(1, request.page) - 1) * limit));
    q.addQueryItem(QStringLiteral("prop"), QStringLiteral("imageinfo"));
    q.addQueryItem(QStringLiteral("iiprop"), QStringLiteral("url|size|mime|extmetadata"));
    q.addQueryItem(QStringLiteral("iiurlwidth"), QStringLiteral("480"));
    q.addQueryItem(QStringLiteral("iiextmetadatafilter"),
                   QStringLiteral("LicenseShortName|Artist|LicenseUrl|AttributionRequired"));
    url.setQuery(q);
    return getJson(makeRequest(url), [callback, kind](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc, kind), ProviderError::none());
    });
}

// ─── Internet Archive ────────────────────────────────────────────────────────────────────────

ProviderInfo InternetArchiveProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("internet-archive");
    i.name = QStringLiteral("Internet Archive");
    i.kinds = {AssetKind::Video, AssetKind::Image};
    i.description = QObject::tr("Public-domain and Creative Commons films and photos from the Internet Archive.");
    i.license = QObject::tr("Public domain or Creative Commons (per item)");
    i.homepage = QUrl(QStringLiteral("https://archive.org/"));
    i.attributionText = QObject::tr("From the Internet Archive");
    i.attributionUrl = QUrl(QStringLiteral("https://archive.org/"));
    i.ownSection = true;
    i.filterIds = {QStringLiteral("commercial")};
    i.responseCacheSeconds = 3600;
    return i;
}

QString InternetArchiveProvider::licenseName(const QString &licenseUrl)
{
    const QString u = licenseUrl.toLower();
    if (u.contains(QLatin1String("publicdomain/zero")))
        return QStringLiteral("CC0 1.0");
    if (u.contains(QLatin1String("publicdomain")))
        return QObject::tr("Public domain");
    const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("licenses/([a-z-]+)/([0-9.]+)")).match(u);
    if (m.hasMatch())
        return QStringLiteral("CC %1 %2").arg(m.captured(1).toUpper(), m.captured(2));
    return QObject::tr("See the item page");
}

SearchPage InternetArchiveProvider::parse(const QJsonDocument &doc, AssetKind kind, int page, int pageSize)
{
    SearchPage out;
    const QJsonObject response = doc.object().value(QStringLiteral("response")).toObject();
    for (const QJsonValue &v : response.value(QStringLiteral("docs")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString id = str(o, "identifier");
        if (id.isEmpty())
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("internet-archive");
        a.id = id;
        a.kind = kind;
        a.title = str(o, "title").simplified();
        if (a.title.isEmpty())
            a.title = id;
        a.author = str(o, "creator");
        a.pageUrl = QUrl(QStringLiteral("https://archive.org/details/") + id);
        a.thumbnailUrl = QUrl(QStringLiteral("https://archive.org/services/img/") + id);
        a.licenseUrl = QUrl(str(o, "licenseurl"));
        a.license = licenseName(a.licenseUrl.toString());
        a.attribution = a.author.isEmpty() ? QObject::tr("\"%1\", Internet Archive, %2").arg(a.title, a.license)
                                           : QObject::tr("\"%1\" by %2, Internet Archive, %3").arg(a.title, a.author, a.license);
        out.items.append(a); // the file itself is picked in download()
    }
    const int found = response.value(QStringLiteral("numFound")).toInt(-1);
    out.totalResults = found;
    out.hasMore = found >= 0 ? page * pageSize < found : out.items.size() >= pageSize;
    return out;
}

RequestHandle InternetArchiveProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const AssetKind kind = request.kind == AssetKind::Image ? AssetKind::Image : AssetKind::Video;
    const int rows = qBound(1, request.pageSize, 100);
    const int page = qMax(1, request.page);
    // Only items whose licence says they may be reused.
    QString q = kind == AssetKind::Image ? QStringLiteral("mediatype:(image)") : QStringLiteral("mediatype:(movies)");
    q += QStringLiteral(" AND (licenseurl:*creativecommons.org* OR licenseurl:*publicdomain*)");
    if (request.filters.value(QStringLiteral("commercial")).toBool())
        q += QStringLiteral(" AND NOT licenseurl:*nc*");
    const QString typed = request.query.trimmed().left(200);
    if (!typed.isEmpty())
        q = QStringLiteral("(%1) AND ").arg(typed) + q;
    QUrl url(QStringLiteral("https://archive.org/advancedsearch.php"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("q"), q);
    for (const char *field : {"identifier", "title", "creator", "licenseurl"})
        query.addQueryItem(QStringLiteral("fl[]"), QString::fromLatin1(field));
    query.addQueryItem(QStringLiteral("sort[]"), QStringLiteral("downloads desc"));
    query.addQueryItem(QStringLiteral("rows"), QString::number(rows));
    query.addQueryItem(QStringLiteral("page"), QString::number(page));
    query.addQueryItem(QStringLiteral("output"), QStringLiteral("json"));
    url.setQuery(query);
    return getJson(makeRequest(url), [callback, kind, page, rows](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc, kind, page, rows), ProviderError::none());
    });
}

QString InternetArchiveProvider::pickFile(const QJsonDocument &metadata, AssetKind kind)
{
    const QJsonArray files = metadata.object().value(QStringLiteral("files")).toArray();
    const QStringList order = kind == AssetKind::Image
        ? QStringList{QStringLiteral("JPEG"), QStringLiteral("PNG"), QStringLiteral("JPEG 2000")}
        : QStringList{QStringLiteral("h.264"), QStringLiteral("h.264 IA"), QStringLiteral("MPEG4"),
                      QStringLiteral("512Kb MPEG4"), QStringLiteral("WebM"), QStringLiteral("Ogg Video")};
    const QStringList suffixes = kind == AssetKind::Image
        ? QStringList{QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png")}
        : QStringList{QStringLiteral("mp4"), QStringLiteral("m4v"), QStringLiteral("webm"), QStringLiteral("ogv"),
                      QStringLiteral("mov")};
    QString best;
    int bestRank = INT_MAX;
    qint64 bestSize = -1;
    for (const QJsonValue &v : files) {
        const QJsonObject f = v.toObject();
        const QString name = str(f, "name");
        const QString format = str(f, "format");
        const QString suffix = QFileInfo(name).suffix().toLower();
        if (name.isEmpty() || !suffixes.contains(suffix) || name.contains(QLatin1String("thumb"), Qt::CaseInsensitive))
            continue;
        int rank = order.indexOf(format);
        if (rank < 0)
            rank = order.size();
        // A picture: the original over resized derivatives. A film: the earliest format above wins,
        // and between equals the larger file (the full film, not a trailer or a sample).
        if (kind == AssetKind::Image && str(f, "source") == QLatin1String("original"))
            rank -= 100;
        const qint64 size = str(f, "size").toLongLong();
        if (rank < bestRank || (rank == bestRank && size > bestSize)) {
            best = name;
            bestRank = rank;
            bestSize = size;
        }
    }
    return best;
}

RequestHandle InternetArchiveProvider::download(const AssetItem &item, DownloadSpecCallback callback)
{
    const QUrl url(QStringLiteral("https://archive.org/metadata/") + item.id);
    return getJson(makeRequest(url), [this, item, callback](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        const QString file = pickFile(doc, item.kind);
        if (file.isEmpty()) {
            callback({}, ProviderError::make(ProviderError::Code::NotFound,
                                             QObject::tr("This Internet Archive item has no %1 file Dafin can use.")
                                                 .arg(item.kind == AssetKind::Image ? QObject::tr("picture") : QObject::tr("video"))));
            return;
        }
        QUrl fileUrl(QStringLiteral("https://archive.org/download/") + item.id + QLatin1Char('/'));
        fileUrl.setPath(fileUrl.path() + file); // QUrl encodes spaces and the like
        callback(fileSpec(item, fileUrl), ProviderError::none());
    });
}

// ─── NASA ────────────────────────────────────────────────────────────────────────────────────

ProviderInfo NasaProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("nasa");
    i.name = QStringLiteral("NASA");
    i.kinds = {AssetKind::Video, AssetKind::Image};
    i.description = QObject::tr("NASA's videos and photos: launches, space, Earth from orbit.");
    i.license = QObject::tr("NASA media usage guidelines (generally not copyrighted)");
    i.homepage = QUrl(QStringLiteral("https://images.nasa.gov/"));
    i.attributionText = QObject::tr("Courtesy of NASA");
    i.attributionUrl = QUrl(QStringLiteral("https://www.nasa.gov/nasa-brand-center/images-and-media/"));
    i.ownSection = true;
    i.filterIds = {QStringLiteral("commercial")};
    i.responseCacheSeconds = 3600;
    return i;
}

SearchPage NasaProvider::parse(const QJsonDocument &doc, AssetKind kind)
{
    SearchPage out;
    const QJsonObject collection = doc.object().value(QStringLiteral("collection")).toObject();
    const QString wanted = kind == AssetKind::Image ? QStringLiteral("image") : QStringLiteral("video");
    for (const QJsonValue &v : collection.value(QStringLiteral("items")).toArray()) {
        const QJsonObject o = v.toObject();
        const QJsonObject data = o.value(QStringLiteral("data")).toArray().at(0).toObject();
        if (str(data, "media_type") != wanted)
            continue;
        const QString id = str(data, "nasa_id");
        if (id.isEmpty())
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("nasa");
        a.id = id;
        a.kind = kind;
        a.title = str(data, "title").simplified();
        a.author = str(data, "photographer");
        if (a.author.isEmpty())
            a.author = str(data, "secondary_creator");
        if (a.author.isEmpty())
            a.author = str(data, "center");
        a.pageUrl = QUrl(QStringLiteral("https://images.nasa.gov/details/") + QString::fromLatin1(QUrl::toPercentEncoding(id)));
        for (const QJsonValue &l : o.value(QStringLiteral("links")).toArray()) {
            const QJsonObject link = l.toObject();
            if (str(link, "rel") == QLatin1String("preview")) {
                a.thumbnailUrl = QUrl(str(link, "href"));
                break;
            }
        }
        if (kind == AssetKind::Video) {
            // The small rendition NASA makes of every video, for the hover preview.
            const QString enc = QString::fromLatin1(QUrl::toPercentEncoding(id));
            a.previewUrl = QUrl(QStringLiteral("https://images-assets.nasa.gov/video/%1/%1~mobile.mp4").arg(enc));
        }
        a.license = QObject::tr("NASA media (not copyrighted)");
        a.licenseUrl = QUrl(QStringLiteral("https://www.nasa.gov/nasa-brand-center/images-and-media/"));
        a.attribution = a.author.isEmpty() || a.author == QLatin1String("NASA")
                            ? QObject::tr("\"%1\", courtesy of NASA").arg(a.title)
                            : QObject::tr("\"%1\", %2, courtesy of NASA").arg(a.title, a.author);
        a.extra.insert(QStringLiteral("assets"), str(o, "href")); // the list of its files
        out.items.append(a);
    }
    for (const QJsonValue &l : collection.value(QStringLiteral("links")).toArray()) {
        if (str(l.toObject(), "rel") == QLatin1String("next"))
            out.hasMore = true;
    }
    out.totalResults = collection.value(QStringLiteral("metadata")).toObject().value(QStringLiteral("total_hits")).toInt(-1);
    return out;
}

RequestHandle NasaProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const AssetKind kind = request.kind == AssetKind::Image ? AssetKind::Image : AssetKind::Video;
    const QString typed = request.query.trimmed().left(200);
    QUrl url;
    if (typed.isEmpty()) {
        // Nothing typed: what people look at most. One list, no further pages.
        if (request.page > 1) {
            callback({}, ProviderError::none());
            return {};
        }
        url = QUrl(QStringLiteral("https://images-assets.nasa.gov/popular.json"));
    } else {
        url = QUrl(QStringLiteral("https://images-api.nasa.gov/search"));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("q"), typed);
        q.addQueryItem(QStringLiteral("media_type"), kind == AssetKind::Image ? QStringLiteral("image") : QStringLiteral("video"));
        q.addQueryItem(QStringLiteral("page"), QString::number(qMax(1, request.page)));
        q.addQueryItem(QStringLiteral("page_size"), QString::number(qBound(1, request.pageSize, 100)));
        url.setQuery(q);
    }
    return getJson(makeRequest(url), [callback, kind](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc, kind), ProviderError::none());
    });
}

QUrl NasaProvider::pickFile(const QJsonDocument &assets, AssetKind kind)
{
    QStringList urls;
    const QJsonValue root = assets.isArray() ? QJsonValue(assets.array()) : QJsonValue(assets.object());
    for (const QJsonValue &v : root.toArray())
        urls.append(v.isObject() ? str(v.toObject(), "href") : v.toString());
    const QStringList order = kind == AssetKind::Image
        ? QStringList{QStringLiteral("~orig.jpg"), QStringLiteral("~orig.png"), QStringLiteral("~large.jpg"),
                      QStringLiteral("~medium.jpg"), QStringLiteral(".jpg"), QStringLiteral(".png")}
        : QStringList{QStringLiteral("~orig.mp4"), QStringLiteral("~large.mp4"), QStringLiteral("~medium.mp4"),
                      QStringLiteral("~mobile.mp4"), QStringLiteral(".mp4"), QStringLiteral(".mov")};
    for (const QString &ending : order) {
        for (QString u : urls) {
            if (!u.toLower().endsWith(ending))
                continue;
            if (u.startsWith(QLatin1String("http://")))
                u.replace(0, 7, QStringLiteral("https://"));
            return QUrl(u);
        }
    }
    return {};
}

RequestHandle NasaProvider::download(const AssetItem &item, DownloadSpecCallback callback)
{
    QString list = item.extra.value(QStringLiteral("assets")).toString();
    if (list.startsWith(QLatin1String("http://")))
        list.replace(0, 7, QStringLiteral("https://"));
    if (list.isEmpty())
        list = QStringLiteral("https://images-api.nasa.gov/asset/") + QString::fromLatin1(QUrl::toPercentEncoding(item.id));
    return getJson(makeRequest(QUrl(list)), [this, item, callback](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        // The search's list is a plain array; /asset/<id> wraps it in collection.items[].href.
        QJsonDocument files = doc;
        if (doc.isObject())
            files = QJsonDocument(doc.object().value(QStringLiteral("collection")).toObject()
                                      .value(QStringLiteral("items")).toArray());
        const QUrl file = pickFile(files, item.kind);
        if (!file.isValid()) {
            callback({}, ProviderError::make(ProviderError::Code::NotFound,
                                             QObject::tr("NASA lists no %1 file for this item.").arg(kindNoun(item.kind))));
            return;
        }
        callback(fileSpec(item, file), ProviderError::none());
    });
}

} // namespace dafin::assets
