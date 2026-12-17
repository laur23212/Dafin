#include "app/online/library/providers/StickerProviders.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUrlQuery>

#include <iterator>

namespace dafin::assets {

namespace {
QString str(const QJsonObject &o, const char *key)
{
    return o.value(QLatin1String(key)).toVariant().toString();
}
} // namespace

// ─── Iconify ─────────────────────────────────────────────────────────────────────────────────

ProviderInfo IconifyProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("iconify");
    i.name = QStringLiteral("Iconify");
    i.kinds = {AssetKind::Sticker};
    i.description = QObject::tr("Over 200,000 open-source icons as SVG (Material, Tabler, Phosphor, Fluent emoji…).");
    i.license = QObject::tr("Open-source, per icon set (MIT, Apache, CC BY, OFL…)");
    i.homepage = QUrl(QStringLiteral("https://icon-sets.iconify.design/"));
    i.attributionText = QObject::tr("Icons via Iconify");
    i.attributionUrl = QUrl(QStringLiteral("https://iconify.design/"));
    i.ownSection = true;
    i.responseCacheSeconds = 24 * 3600;
    return i;
}

SearchPage IconifyProvider::parse(const QJsonDocument &doc, int start, int pageSize)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    const QJsonObject sets = root.value(QStringLiteral("collections")).toObject();
    for (const QJsonValue &v : root.value(QStringLiteral("icons")).toArray()) {
        const QString full = v.toString(); // "mdi:home"
        const QString prefix = full.section(QLatin1Char(':'), 0, 0);
        const QString name = full.section(QLatin1Char(':'), 1);
        if (prefix.isEmpty() || name.isEmpty())
            continue;
        const QJsonObject set = sets.value(prefix).toObject();
        const QJsonObject license = set.value(QStringLiteral("license")).toObject();
        const QJsonObject author = set.value(QStringLiteral("author")).toObject();
        AssetItem a;
        a.providerId = QStringLiteral("iconify");
        a.id = full;
        a.kind = AssetKind::Sticker;
        a.title = util::prettyTitle(QString(name).replace(QLatin1Char('-'), QLatin1Char(' ')));
        a.author = str(author, "name");
        a.authorUrl = QUrl(str(author, "url"));
        a.pageUrl = QUrl(QStringLiteral("https://icon-sets.iconify.design/%1/%2/").arg(prefix, name));
        // White, so a one-colour icon shows on the dark card and on video; colourful icons
        // ignore the colour. Thumbnails small, the file large enough to stay sharp when scaled.
        const QString base = QStringLiteral("https://api.iconify.design/%1/%2.svg").arg(prefix, name);
        a.thumbnailUrl = QUrl(base + QStringLiteral("?color=%23ffffff&height=128"));
        a.previewUrl = a.thumbnailUrl;
        a.downloadUrl = QUrl(base + QStringLiteral("?color=%23ffffff&height=512"));
        a.license = str(license, "title");
        if (a.license.isEmpty())
            a.license = str(license, "spdx");
        a.licenseUrl = QUrl(str(license, "url"));
        const QString setName = str(set, "name");
        a.attribution = setName.isEmpty() ? QObject::tr("Icon \"%1\" via Iconify").arg(full)
                                          : QObject::tr("Icon \"%1\" from %2 (%3)").arg(name, setName, a.license);
        a.extra.insert(QStringLiteral("format"), QStringLiteral("svg"));
        out.items.append(a);
    }
    const int total = root.value(QStringLiteral("total")).toInt(-1);
    out.totalResults = total;
    // Iconify answers at most `limit` names; a full page means there may be more after it.
    out.hasMore = out.items.size() >= pageSize && (total < 0 || start + out.items.size() < 999);
    return out;
}

RequestHandle IconifyProvider::search(const SearchRequest &request, SearchCallback callback)
{
    // The API wants 32..999 results per call and counts from `start`.
    const int limit = qBound(32, request.pageSize, 200);
    const int start = (qMax(1, request.page) - 1) * limit;
    QString query = request.query.trimmed().left(100);
    if (query.isEmpty())
        query = QStringLiteral("arrow"); // something to look at before the first search
    QUrl url(QStringLiteral("https://api.iconify.design/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"), query);
    q.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    q.addQueryItem(QStringLiteral("start"), QString::number(start));
    url.setQuery(q);
    return getJson(makeRequest(url), [callback, start, limit](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc, start, limit), ProviderError::none());
    });
}

// ─── GIPHY ───────────────────────────────────────────────────────────────────────────────────

ProviderInfo GiphyProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("giphy");
    i.name = QStringLiteral("GIPHY");
    i.kinds = {AssetKind::Sticker};
    i.description = QObject::tr("Animated GIF stickers with transparent backgrounds.");
    i.license = QObject::tr("GIPHY Terms of Service");
    i.homepage = QUrl(QStringLiteral("https://giphy.com/stickers"));
    i.signupUrl = QUrl(QStringLiteral("https://developers.giphy.com/dashboard/"));
    i.attributionText = QObject::tr("Powered by GIPHY");
    i.attributionUrl = QUrl(QStringLiteral("https://giphy.com/"));
    i.requiresAccount = true;
    i.ownSection = true;
    i.fields = {{QStringLiteral("apiKey"), QObject::tr("API key"), true, false, QObject::tr("Paste your GIPHY API key")}};
    i.accountHint = QObject::tr("Create a free app on the GIPHY developer dashboard (choose API, not SDK) and paste its key.");
    i.responseCacheSeconds = 3600;
    return i;
}

SearchPage GiphyProvider::parse(const QJsonDocument &doc, int offset, int pageSize)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    for (const QJsonValue &v : root.value(QStringLiteral("data")).toArray()) {
        const QJsonObject o = v.toObject();
        const QJsonObject images = o.value(QStringLiteral("images")).toObject();
        const QJsonObject original = images.value(QStringLiteral("original")).toObject();
        const QString file = str(original, "url");
        if (file.isEmpty())
            continue;
        QString still = str(images.value(QStringLiteral("fixed_height_still")).toObject(), "url");
        if (still.isEmpty())
            still = str(images.value(QStringLiteral("original_still")).toObject(), "url");
        QString moving = str(images.value(QStringLiteral("fixed_height")).toObject(), "url");
        AssetItem a;
        a.providerId = QStringLiteral("giphy");
        a.id = str(o, "id");
        a.kind = AssetKind::Sticker;
        a.title = str(o, "title").simplified();
        if (a.title.isEmpty())
            a.title = QObject::tr("GIPHY sticker");
        a.author = str(o, "username");
        a.pageUrl = QUrl(str(o, "url"));
        a.thumbnailUrl = QUrl(still.isEmpty() ? file : still);
        a.previewUrl = QUrl(moving.isEmpty() ? file : moving);
        a.downloadUrl = QUrl(file);
        a.width = original.value(QStringLiteral("width")).toVariant().toInt();
        a.height = original.value(QStringLiteral("height")).toVariant().toInt();
        a.license = QObject::tr("GIPHY Terms of Service");
        a.licenseUrl = QUrl(QStringLiteral("https://support.giphy.com/hc/en-us/articles/360020027752-GIPHY-Terms-of-Service"));
        a.attribution = a.author.isEmpty() ? QObject::tr("Sticker via GIPHY")
                                           : QObject::tr("Sticker by %1 via GIPHY").arg(a.author);
        a.extra.insert(QStringLiteral("format"), QStringLiteral("gif"));
        out.items.append(a);
    }
    const QJsonObject pagination = root.value(QStringLiteral("pagination")).toObject();
    const int total = pagination.value(QStringLiteral("total_count")).toInt(-1);
    out.totalResults = total;
    out.hasMore = total >= 0 ? offset + pageSize < total : out.items.size() >= pageSize;
    return out;
}

RequestHandle GiphyProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const QString key = credentials().value(QStringLiteral("apiKey")).toString();
    if (key.isEmpty()) {
        callback({}, ProviderError::make(ProviderError::Code::AuthRequired,
                                         QObject::tr("Connect GIPHY in Settings to browse its stickers.")));
        return {};
    }
    const int limit = qBound(1, request.pageSize, 50);
    const int offset = (qMax(1, request.page) - 1) * limit;
    const QString typed = request.query.trimmed().left(50);
    QUrl url(typed.isEmpty() ? QStringLiteral("https://api.giphy.com/v1/stickers/trending")
                             : QStringLiteral("https://api.giphy.com/v1/stickers/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("api_key"), key);
    if (!typed.isEmpty())
        q.addQueryItem(QStringLiteral("q"), typed);
    q.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    q.addQueryItem(QStringLiteral("offset"), QString::number(offset));
    q.addQueryItem(QStringLiteral("rating"), QStringLiteral("g"));
    url.setQuery(q);
    return getJson(makeRequest(url), [callback, offset, limit](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc, offset, limit), ProviderError::none());
    });
}

// ─── Flaticon (through the Magnific API) ─────────────────────────────────────────────────────

namespace {
const QString kMagnificIcons = QStringLiteral("https://api.magnific.com/v1/icons");
} // namespace

ProviderInfo FlaticonProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("flaticon");
    i.name = QStringLiteral("Flaticon");
    i.kinds = {AssetKind::Sticker};
    i.description = QObject::tr("Millions of free icons and stickers from Flaticon, as SVG or PNG.");
    i.license = QObject::tr("Flaticon free icons, under the Magnific API licence");
    i.homepage = QUrl(QStringLiteral("https://www.flaticon.com/"));
    i.signupUrl = QUrl(QStringLiteral("https://docs.magnific.com/"));
    i.attributionText = QObject::tr("Icons from Flaticon");
    i.attributionUrl = QUrl(QStringLiteral("https://www.flaticon.com/"));
    i.requiresAccount = true;
    i.ownSection = true;
    i.fields = {{QStringLiteral("apiKey"), QObject::tr("API key"), true, false,
                 QObject::tr("Paste your Magnific (Freepik) API key")}};
    i.accountHint = QObject::tr("Flaticon's icons come through the Magnific API (Freepik's new name; a Freepik API "
                                "key works too). Create a key in its developer dashboard. It is paid per request "
                                "after a trial credit, so Dafin keeps each search for a day and only searches when "
                                "this section is open.");
    i.responseCacheSeconds = 24 * 3600;
    return i;
}

QNetworkRequest FlaticonProvider::apiRequest(const QUrl &url, const QString &key) const
{
    QNetworkRequest r = makeRequest(url);
    r.setRawHeader("x-magnific-api-key", key.toUtf8());
    r.setRawHeader("Accept-Language", "en-US");
    return r;
}

SearchPage FlaticonProvider::parse(const QJsonDocument &doc, int pageSize)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    const QJsonArray data = root.value(QStringLiteral("data")).toArray();
    for (const QJsonValue &v : data) {
        const QJsonObject o = v.toObject();
        const QString id = str(o, "id");
        if (id.isEmpty())
            continue;
        // The search asks for free icons only; a premium one would fail at download, so it is not shown.
        if (o.contains(QStringLiteral("free_svg")) && !o.value(QStringLiteral("free_svg")).toBool())
            continue;
        // The smallest thumbnail at least 128 px wide, else the largest there is.
        QString thumb;
        int thumbWidth = 0;
        for (const QJsonValue &t : o.value(QStringLiteral("thumbnails")).toArray()) {
            const QJsonObject to = t.toObject();
            const QString url = str(to, "url");
            const int w = to.value(QStringLiteral("width")).toInt();
            if (url.isEmpty())
                continue;
            const bool better = thumb.isEmpty() || (thumbWidth < 128 ? w > thumbWidth : (w >= 128 && w < thumbWidth));
            if (better) {
                thumb = url;
                thumbWidth = w;
            }
        }
        if (thumb.isEmpty())
            continue;
        const QJsonObject author = o.value(QStringLiteral("author")).toObject();
        const QString slug = str(o, "slug");
        const QString authorSlug = str(author, "slug");
        AssetItem a;
        a.providerId = QStringLiteral("flaticon");
        a.id = id;
        a.kind = AssetKind::Sticker;
        a.title = util::prettyTitle(str(o, "name"));
        if (a.title.isEmpty())
            a.title = QObject::tr("Flaticon icon");
        a.author = str(author, "name").simplified();
        if (!authorSlug.isEmpty())
            a.authorUrl = QUrl(QStringLiteral("https://www.flaticon.com/authors/%1").arg(authorSlug));
        a.pageUrl = QUrl(slug.isEmpty() ? QStringLiteral("https://www.flaticon.com/search?word=%1").arg(id)
                                        : QStringLiteral("https://www.flaticon.com/free-icon/%1_%2").arg(slug, id));
        a.thumbnailUrl = QUrl(thumb);
        a.previewUrl = a.thumbnailUrl;
        // downloadUrl stays empty: download() asks the API for a signed link (that is the paid call).
        a.license = QObject::tr("Flaticon free icon (Magnific API licence)");
        a.licenseUrl = QUrl(QStringLiteral("https://www.magnific.com/legal/terms-of-use#api-services"));
        a.attribution = a.author.isEmpty() ? QObject::tr("Icon \"%1\" from Flaticon").arg(a.title)
                                           : QObject::tr("Icon \"%1\" by %2 from Flaticon").arg(a.title, a.author);
        a.extra.insert(QStringLiteral("format"), QStringLiteral("svg"));
        const QString style = str(o.value(QStringLiteral("style")).toObject(), "name");
        if (!style.isEmpty())
            a.extra.insert(QStringLiteral("style"), style);
        out.items.append(a);
    }
    const QJsonObject pagination = root.value(QStringLiteral("meta")).toObject().value(QStringLiteral("pagination")).toObject();
    const int current = pagination.value(QStringLiteral("current_page")).toInt();
    const int last = pagination.value(QStringLiteral("last_page")).toInt();
    out.totalResults = pagination.value(QStringLiteral("total")).toInt(-1);
    // Count the answer's own rows, not the ones kept, so skipped premium icons don't end the list.
    out.hasMore = last > 0 ? current < last : data.size() >= pageSize;
    return out;
}

QUrl FlaticonProvider::downloadLink(const QJsonDocument &doc, QString *fileName)
{
    const QJsonObject data = doc.object().value(QStringLiteral("data")).toObject();
    if (fileName)
        *fileName = str(data, "filename");
    const QUrl url(str(data, "url"));
    return url.isValid() && url.scheme().startsWith(QLatin1String("http")) ? url : QUrl();
}

bool FlaticonProvider::isPremiumRefusal(int httpStatus, const QByteArray &body)
{
    return httpStatus == 403 && body.toLower().contains("premium");
}

RequestHandle FlaticonProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const QString key = credentials().value(QStringLiteral("apiKey")).toString();
    if (key.isEmpty()) {
        callback({}, ProviderError::make(ProviderError::Code::AuthRequired,
                                         QObject::tr("Add a Magnific (Freepik) API key in Settings to browse Flaticon.")));
        return {};
    }
    const int perPage = qBound(10, request.pageSize, 100);
    QUrl url(kMagnificIcons);
    QUrlQuery q;
    // Nothing typed: the list by relevance (the API's own "popular" order).
    const QString typed = request.query.trimmed().left(100);
    if (!typed.isEmpty())
        q.addQueryItem(QStringLiteral("term"), typed);
    q.addQueryItem(QStringLiteral("page"), QString::number(qMax(1, request.page)));
    q.addQueryItem(QStringLiteral("per_page"), QString::number(perPage));
    q.addQueryItem(QStringLiteral("order"), QStringLiteral("relevance"));
    q.addQueryItem(QStringLiteral("thumbnail_size"), QStringLiteral("128"));
    q.addQueryItem(QStringLiteral("filters[free_svg]"), QStringLiteral("free"));
    url.setQuery(q);
    return getJson(apiRequest(url, key), [callback, perPage](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc, perPage), ProviderError::none());
    });
}

RequestHandle FlaticonProvider::download(const AssetItem &item, DownloadSpecCallback callback)
{
    const QString key = credentials().value(QStringLiteral("apiKey")).toString();
    if (key.isEmpty()) {
        callback({}, ProviderError::make(ProviderError::Code::AuthRequired,
                                         QObject::tr("To download from Flaticon, add your Magnific (Freepik) API key in "
                                                     "Settings > Asset Providers.")));
        return {};
    }
    RequestHandle handle;
    requestFile(item, QStringLiteral("svg"), key, handle, callback);
    return handle;
}

void FlaticonProvider::requestFile(const AssetItem &item, const QString &format, const QString &key,
                                   RequestHandle handle, DownloadSpecCallback callback)
{
    QUrl url(kMagnificIcons + QLatin1Char('/') + QString::fromLatin1(QUrl::toPercentEncoding(item.id))
             + QStringLiteral("/download"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("format"), format);
    if (format == QLatin1String("png"))
        q.addQueryItem(QStringLiteral("png_size"), QStringLiteral("512"));
    url.setQuery(q);
    QNetworkReply *reply = context()->network()->get(apiRequest(url, key));
    // The PNG retry is a second reply: cancelling stops its callback through the shared flag, though
    // only the first reply is aborted.
    handle.attach(reply);
    const std::shared_ptr<bool> cancelled = handle.flag();
    QObject::connect(reply, &QNetworkReply::finished, reply,
                     [this, reply, cancelled, item, format, key, handle, callback]() {
        reply->deleteLater();
        if (*cancelled)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const bool svg = format == QLatin1String("svg");
        if (reply->error() != QNetworkReply::NoError) {
            // A premium icon is refused with 403, which errorFor() would take for a rejected key.
            if (isPremiumRefusal(status, reply->peek(4096))) {
                callback({}, ProviderError::make(ProviderError::Code::Forbidden,
                                                 QObject::tr("This icon is premium on Flaticon; only free icons can be "
                                                             "downloaded."),
                                                 status));
                return;
            }
            // An icon without the asked format: PNG once (never for a key, quota or connection problem).
            if (svg && (status == 400 || status == 404 || status == 422)) {
                requestFile(item, QStringLiteral("png"), key, handle, callback);
                return;
            }
            callback({}, errorFor(reply));
            return;
        }
        QString fileName;
        const QUrl link = downloadLink(QJsonDocument::fromJson(reply->readAll()), &fileName);
        if (link.isEmpty()) {
            if (svg) {
                requestFile(item, QStringLiteral("png"), key, handle, callback);
                return;
            }
            callback({}, ProviderError::make(ProviderError::Code::BadResponse,
                                             QObject::tr("Flaticon sent a response Dafin could not read.")));
            return;
        }
        // The link is signed and short-lived: used at once, never stored.
        DownloadSpec spec = fileSpec(item, link);
        spec.suggestedFileName = util::safeFileName(item.title) + QStringLiteral(" [") + util::safeFileName(item.id)
                               + QStringLiteral("].") + format;
        callback(spec, ProviderError::none());
    });
}

// ─── Lordicon ────────────────────────────────────────────────────────────────────────────────

namespace {
const QString kLordiconApi = QStringLiteral("https://api.lordicon.com/v1");
} // namespace

QUrl LordiconProvider::attributionLink()
{
    // The link the API guidelines ask for (UTM parameters naming the app).
    return QUrl(QStringLiteral("https://lordicon.com/icons/?utm_source=dafin&utm_medium=referral"));
}

ProviderInfo LordiconProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("lordicon");
    i.name = QStringLiteral("Lordicon");
    i.kinds = {AssetKind::Sticker};
    i.description = QObject::tr("Thousands of free animated icons, as Lottie animations you can drag onto the timeline.");
    i.license = QObject::tr("Lordicon Free licence (credit Lordicon)");
    i.homepage = attributionLink();
    i.signupUrl = QUrl(QStringLiteral("https://lordicon.com/account/api"));
    i.attributionText = QObject::tr("Animated icons by Lordicon");
    i.attributionUrl = attributionLink();
    i.requiresAccount = true;
    i.ownSection = true;
    i.fields = {{QStringLiteral("apiToken"), QObject::tr("API token"), true, false,
                 QObject::tr("Paste your Lordicon API token")}};
    i.accountHint = QObject::tr("Sign in on lordicon.com, open Account > API, register an API project on the free "
                                "plan (API FREE) and paste its token. Free icons only; credit Lordicon in videos "
                                "that use them.");
    // The file links in an answer are signed and expire, so answers are not kept long.
    i.responseCacheSeconds = 600;
    return i;
}

QNetworkRequest LordiconProvider::apiRequest(const QUrl &url, const QString &token) const
{
    QNetworkRequest r = makeRequest(url);
    r.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    return r;
}

SearchPage LordiconProvider::parse(const QJsonDocument &doc, int pageSize)
{
    SearchPage out;
    // Documented as a bare array; an object with "data" is read too, in case it is wrapped later.
    const QJsonArray list = doc.isArray() ? doc.array() : doc.object().value(QStringLiteral("data")).toArray();
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        const QString family = str(o, "family");
        const QString style = str(o, "style");
        const int index = o.value(QStringLiteral("index")).toVariant().toInt();
        const QJsonObject files = o.value(QStringLiteral("files")).toObject();
        const QString json = str(files, "json");
        // Premium icons come with a preview only on the free plan: nothing to download, not shown.
        if (family.isEmpty() || style.isEmpty() || index <= 0 || json.isEmpty()
            || o.value(QStringLiteral("premium")).toBool())
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("lordicon");
        a.id = QStringLiteral("%1-%2-%3").arg(family, style).arg(index);
        a.kind = AssetKind::Sticker;
        a.title = str(o, "title").simplified();
        if (a.title.isEmpty())
            a.title = util::prettyTitle(str(o, "name").replace(QLatin1Char('-'), QLatin1Char(' ')));
        if (a.title.isEmpty())
            a.title = QObject::tr("Lordicon icon");
        a.author = QStringLiteral("Lordicon");
        a.authorUrl = attributionLink();
        a.pageUrl = attributionLink();
        QString still = str(files, "preview");
        if (still.isEmpty())
            still = str(files, "svg");
        a.thumbnailUrl = QUrl(still);
        // The Lottie itself: Dafin fetches it once and draws the card from the copy it keeps.
        a.previewUrl = QUrl(json);
        a.downloadUrl = QUrl(json);
        a.license = QObject::tr("Lordicon Free licence (credit Lordicon)");
        a.licenseUrl = QUrl(QStringLiteral("https://lordicon.com/licenses"));
        a.attribution = QObject::tr("Animated icon \"%1\" by Lordicon (lordicon.com)").arg(a.title);
        a.extra.insert(QStringLiteral("format"), QStringLiteral("lottie"));
        a.extra.insert(QStringLiteral("family"), family);
        a.extra.insert(QStringLiteral("style"), style);
        a.extra.insert(QStringLiteral("index"), index);
        out.items.append(a);
    }
    // Totals are in response headers only; a full page means there may be another.
    out.hasMore = list.size() >= pageSize;
    return out;
}

qint64 LordiconProvider::linkExpiry(const QUrl &url)
{
    // A signed link carries a JWT (header.payload.signature) in its path, perhaps followed by ".json".
    const QStringList segments = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &segment : segments) {
        const QStringList parts = segment.split(QLatin1Char('.'));
        if (parts.size() < 3 || !parts.first().startsWith(QLatin1String("eyJ")))
            continue;
        const QByteArray payload = QByteArray::fromBase64(parts.at(1).toLatin1(), QByteArray::Base64UrlEncoding);
        const QJsonValue exp = QJsonDocument::fromJson(payload).object().value(QStringLiteral("exp"));
        if (exp.isDouble())
            return qint64(exp.toDouble());
    }
    return 0;
}

RequestHandle LordiconProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const QString token = credentials().value(QStringLiteral("apiToken")).toString();
    if (token.isEmpty()) {
        callback({}, ProviderError::make(ProviderError::Code::AuthRequired,
                                         QObject::tr("Add a Lordicon API token in Settings to browse its icons.")));
        return {};
    }
    const int perPage = qBound(1, request.pageSize, 100);
    QUrl url(kLordiconApi + QStringLiteral("/icons"));
    QUrlQuery q;
    const QString typed = request.query.trimmed().left(100);
    if (!typed.isEmpty())
        q.addQueryItem(QStringLiteral("search"), typed);
    q.addQueryItem(QStringLiteral("premium"), QStringLiteral("false"));
    q.addQueryItem(QStringLiteral("page"), QString::number(qMax(1, request.page)));
    q.addQueryItem(QStringLiteral("per_page"), QString::number(perPage));
    url.setQuery(q);
    return getJson(apiRequest(url, token), [callback, perPage](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc, perPage), ProviderError::none());
    });
}

DownloadSpec LordiconProvider::spec(const AssetItem &item, const QUrl &json, const QString &token) const
{
    DownloadSpec s = fileSpec(item, json);
    // The link is signed; the token goes along only to Lordicon's own host.
    if (json.host() == QLatin1String("api.lordicon.com"))
        s.request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    s.suggestedFileName = util::safeFileName(item.title) + QStringLiteral(" [") + util::safeFileName(item.id)
                        + QStringLiteral("].json");
    return s;
}

void LordiconProvider::track(const AssetItem &item, const QString &token)
{
    // Required by the API terms for every icon put into a project. Nothing waits on it.
    QNetworkRequest r = apiRequest(QUrl(kLordiconApi + QStringLiteral("/download/track")), token);
    r.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    const QJsonObject body{{QStringLiteral("family"), item.extra.value(QStringLiteral("family")).toString()},
                           {QStringLiteral("style"), item.extra.value(QStringLiteral("style")).toString()},
                           {QStringLiteral("index"), item.extra.value(QStringLiteral("index")).toInt()}};
    QNetworkReply *reply = context()->network()->post(r, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QObject::connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
}

RequestHandle LordiconProvider::download(const AssetItem &item, DownloadSpecCallback callback)
{
    const QString token = credentials().value(QStringLiteral("apiToken")).toString();
    if (token.isEmpty()) {
        callback({}, ProviderError::make(ProviderError::Code::AuthRequired,
                                         QObject::tr("To download from Lordicon, add your API token in Settings > "
                                                     "Asset Providers.")));
        return {};
    }
    // The card's link still has two minutes or more (or says nothing about expiry): use it.
    const qint64 expiry = linkExpiry(item.downloadUrl);
    if (item.downloadUrl.isValid()
        && (expiry == 0 || expiry > QDateTime::currentSecsSinceEpoch() + 120)) {
        track(item, token);
        callback(spec(item, item.downloadUrl, token), ProviderError::none());
        return {};
    }
    // Otherwise ask for this one icon again, for a fresh link.
    QUrl url(kLordiconApi + QStringLiteral("/icons"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("family"), item.extra.value(QStringLiteral("family")).toString());
    q.addQueryItem(QStringLiteral("style"), item.extra.value(QStringLiteral("style")).toString());
    q.addQueryItem(QStringLiteral("index"), QString::number(item.extra.value(QStringLiteral("index")).toInt()));
    q.addQueryItem(QStringLiteral("per_page"), QStringLiteral("1"));
    url.setQuery(q);
    return getJson(apiRequest(url, token), [this, item, token, callback](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        for (const AssetItem &fresh : parse(doc, 1).items) {
            if (fresh.id == item.id) {
                track(item, token);
                callback(spec(item, fresh.downloadUrl, token), ProviderError::none());
                return;
            }
        }
        callback({}, ProviderError::make(ProviderError::Code::NotFound,
                                         QObject::tr("Lordicon no longer offers this icon for free.")));
    });
}

// ─── DiceBear ────────────────────────────────────────────────────────────────────────────────

namespace {
struct DiceStyle
{
    const char *id;
    const char *name;
    const char *license;
    const char *author;
};

// Licences as DiceBear lists them for each style (dicebear.com/licenses).
const DiceStyle kDiceStyles[] = {
    {"adventurer", "Adventurer", "CC BY 4.0", "Lisa Wischofsky"},
    {"adventurer-neutral", "Adventurer Neutral", "CC BY 4.0", "Lisa Wischofsky"},
    {"avataaars", "Avataaars", "Free for personal and commercial use", "Pablo Stanley"},
    {"avataaars-neutral", "Avataaars Neutral", "Free for personal and commercial use", "Pablo Stanley"},
    {"big-ears", "Big Ears", "CC BY 4.0", "The Visual Team"},
    {"big-ears-neutral", "Big Ears Neutral", "CC BY 4.0", "The Visual Team"},
    {"big-smile", "Big Smile", "CC BY 4.0", "Ashley Seo"},
    {"bottts", "Bottts", "Free for personal and commercial use", "Pablo Stanley"},
    {"bottts-neutral", "Bottts Neutral", "Free for personal and commercial use", "Pablo Stanley"},
    {"croodles", "Croodles", "CC BY 4.0", "vijay verma"},
    {"croodles-neutral", "Croodles Neutral", "CC BY 4.0", "vijay verma"},
    {"dylan", "Dylan", "CC BY 4.0", "Natalia Spivak"},
    {"fun-emoji", "Fun Emoji", "CC BY 4.0", "Davis Uche"},
    {"glass", "Glass", "CC0 1.0", "DiceBear"},
    {"icons", "Icons", "MIT", "Bootstrap"},
    {"identicon", "Identicon", "CC0 1.0", "DiceBear"},
    {"initials", "Initials", "CC0 1.0", "DiceBear"},
    {"lorelei", "Lorelei", "CC0 1.0", "Lisa Wischofsky"},
    {"lorelei-neutral", "Lorelei Neutral", "CC0 1.0", "Lisa Wischofsky"},
    {"micah", "Micah", "CC BY 4.0", "Micah Lanier"},
    {"miniavs", "Miniavs", "CC BY 4.0", "Webpixels"},
    {"notionists", "Notionists", "CC0 1.0", "Zoish"},
    {"notionists-neutral", "Notionists Neutral", "CC0 1.0", "Zoish"},
    {"open-peeps", "Open Peeps", "CC0 1.0", "Pablo Stanley"},
    {"personas", "Personas", "CC BY 4.0", "Draftbit"},
    {"pixel-art", "Pixel Art", "CC0 1.0", "DiceBear"},
    {"pixel-art-neutral", "Pixel Art Neutral", "CC0 1.0", "DiceBear"},
    {"rings", "Rings", "CC0 1.0", "DiceBear"},
    {"shapes", "Shapes", "CC0 1.0", "DiceBear"},
    {"thumbs", "Thumbs", "CC0 1.0", "DiceBear"},
};
constexpr int kDiceMaxPages = 12;
} // namespace

ProviderInfo DiceBearProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("dicebear");
    i.name = QStringLiteral("DiceBear avatars");
    i.kinds = {AssetKind::Sticker};
    i.description = QObject::tr("Avatars made from a name: type it in the search box to see it in every style.");
    i.license = QObject::tr("Per style (CC BY 4.0, CC0 or free for any use)");
    i.homepage = QUrl(QStringLiteral("https://www.dicebear.com/"));
    i.attributionText = QObject::tr("Avatars by DiceBear");
    i.attributionUrl = QUrl(QStringLiteral("https://www.dicebear.com/licenses/"));
    i.ownSection = true;
    i.responseCacheSeconds = 24 * 3600;
    return i;
}

QStringList DiceBearProvider::styles()
{
    QStringList out;
    for (const DiceStyle &s : kDiceStyles)
        out.append(QString::fromLatin1(s.id));
    return out;
}

SearchPage DiceBearProvider::makePage(const QString &typed, int page)
{
    SearchPage out;
    page = qMax(1, page);
    // Nothing typed: a few sample names, one per page. Typed: that name, then variations of it.
    static const QStringList samples = {QStringLiteral("Dafin"), QStringLiteral("Ana"), QStringLiteral("Mihai"),
                                        QStringLiteral("Sky"), QStringLiteral("Robo"), QStringLiteral("Luna")};
    const QString name = typed.trimmed().left(60);
    const QString seed = name.isEmpty() ? samples.value((page - 1) % samples.size())
                                        : page == 1 ? name : QStringLiteral("%1 %2").arg(name).arg(page);
    const QString enc = QString::fromLatin1(QUrl::toPercentEncoding(seed));
    for (const DiceStyle &s : kDiceStyles) {
        const QString style = QString::fromLatin1(s.id);
        const QString base = QStringLiteral("https://api.dicebear.com/9.x/%1/svg?seed=%2").arg(style, enc);
        AssetItem a;
        a.providerId = QStringLiteral("dicebear");
        a.id = style + QLatin1Char('-')
             + seed.toLower().replace(QRegularExpression(QStringLiteral("[^\\p{L}\\p{N}]+")), QStringLiteral("-"));
        a.kind = AssetKind::Sticker;
        a.title = QStringLiteral("%1 · %2").arg(QString::fromLatin1(s.name), seed);
        a.author = QString::fromLatin1(s.author);
        a.pageUrl = QUrl(QStringLiteral("https://www.dicebear.com/styles/%1/").arg(style));
        a.thumbnailUrl = QUrl(base + QStringLiteral("&size=160"));
        a.previewUrl = a.thumbnailUrl;
        a.downloadUrl = QUrl(base + QStringLiteral("&size=512"));
        a.license = QString::fromLatin1(s.license);
        a.licenseUrl = QUrl(QStringLiteral("https://www.dicebear.com/licenses/"));
        a.attribution = QObject::tr("\"%1\" avatar style by %2 (%3), via DiceBear")
                            .arg(QString::fromLatin1(s.name), a.author, a.license);
        a.extra.insert(QStringLiteral("format"), QStringLiteral("svg"));
        out.items.append(a);
    }
    out.hasMore = page < kDiceMaxPages;
    out.totalResults = int(std::size(kDiceStyles)) * kDiceMaxPages;
    return out;
}

RequestHandle DiceBearProvider::search(const SearchRequest &request, SearchCallback callback)
{
    callback(makePage(request.query, request.page), ProviderError::none());
    return {};
}

// ─── LottieFiles ─────────────────────────────────────────────────────────────────────────────

ProviderInfo LottieFilesProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("lottiefiles");
    i.name = QStringLiteral("LottieFiles");
    i.kinds = {AssetKind::Sticker};
    i.description = QObject::tr("Free Lottie animations. Bring one in by pasting its link; it is kept in My Lotties.");
    i.license = QObject::tr("Lottie Simple License (free animations)");
    i.homepage = QUrl(QStringLiteral("https://lottiefiles.com/free-animations"));
    i.ownSection = true;
    i.browseHint = QObject::tr("LottieFiles can't be searched from inside Dafin yet: it has no public search for apps. "
                               "Open LottieFiles, pick a free animation, copy its Lottie JSON link (or download the "
                               "file) and paste the link in the box above, or drop the file here. It lands in My "
                               "Lotties, ready to drag onto the timeline.");
    return i;
}

RequestHandle LottieFilesProvider::search(const SearchRequest &request, SearchCallback callback)
{
    Q_UNUSED(request);
    callback({}, ProviderError::none());
    return {};
}

} // namespace dafin::assets
