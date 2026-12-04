#include "app/online/library/providers/CoverrProvider.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QUrlQuery>

namespace dafin::assets {

ProviderInfo CoverrProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("coverr");
    i.name = QStringLiteral("Coverr");
    i.kinds = {AssetKind::Video};
    i.description = QObject::tr("Free stock videos from Coverr.");
    i.license = QStringLiteral("Coverr License");
    i.homepage = QUrl(QStringLiteral("https://coverr.co/"));
    i.signupUrl = QUrl(QStringLiteral("https://coverr.co/developers"));
    i.attributionText = QObject::tr("Videos from Coverr");
    i.attributionUrl = QUrl(QStringLiteral("https://coverr.co/"));
    i.requiresAccount = true;
    i.fields = {{QStringLiteral("apiKey"), QObject::tr("API key"), true, false, QObject::tr("Paste your Coverr API key")}};
    i.accountHint = QObject::tr("Create a free Coverr account and add an app on coverr.co/developers to get a key. "
                                "The free key allows 50 searches an hour, so results are kept for an hour.");
    // 50 calls an hour: every page a grid shows is one call, so keep answers for the hour.
    i.responseCacheSeconds = 3600;
    return i;
}

namespace {
QString str(const QJsonObject &o, const char *key)
{
    return o.value(QLatin1String(key)).toVariant().toString();
}
} // namespace

SearchPage CoverrProvider::parse(const QJsonDocument &doc, int page, int pageSize)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    for (const QJsonValue &v : root.value(QStringLiteral("hits")).toArray()) {
        const QJsonObject o = v.toObject();
        const QJsonObject urls = o.value(QStringLiteral("urls")).toObject();
        QString file = str(urls, "mp4_download");
        if (file.isEmpty())
            file = str(urls, "mp4");
        if (file.isEmpty())
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("coverr");
        a.id = str(o, "id");
        a.kind = AssetKind::Video;
        a.title = str(o, "title");
        if (a.title.isEmpty())
            a.title = QObject::tr("Coverr video %1").arg(a.id);
        a.pageUrl = QUrl(QStringLiteral("https://coverr.co/videos/") + str(o, "slug"));
        QString thumb = str(o, "thumbnail");
        if (thumb.isEmpty())
            thumb = str(o, "poster");
        a.thumbnailUrl = QUrl(thumb);
        QString preview = str(urls, "mp4_preview");
        a.previewUrl = QUrl(preview.isEmpty() ? str(urls, "mp4") : preview);
        a.downloadUrl = QUrl(file);
        a.width = o.value(QStringLiteral("max_width")).toInt();
        a.height = o.value(QStringLiteral("max_height")).toInt();
        a.durationSeconds = o.value(QStringLiteral("duration")).toVariant().toDouble();
        a.license = QStringLiteral("Coverr License");
        a.licenseUrl = QUrl(QStringLiteral("https://coverr.co/license"));
        a.attribution = QObject::tr("Video from Coverr");
        out.items.append(a);
    }
    // Coverr counts pages from 0: "page" is the one answered, "pages" how many there are.
    const int pages = root.value(QStringLiteral("pages")).toInt(-1);
    out.totalResults = root.value(QStringLiteral("total")).toInt(-1);
    out.hasMore = pages >= 0 ? page < pages : out.items.size() >= pageSize;
    return out;
}

RequestHandle CoverrProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const QString key = credentials().value(QStringLiteral("apiKey")).toString();
    if (key.isEmpty()) {
        callback({}, ProviderError::make(ProviderError::Code::AuthRequired,
                                         QObject::tr("Connect Coverr in Settings to browse its videos.")));
        return {};
    }
    const int pageSize = qBound(1, request.pageSize, 100);
    const int page = qMax(1, request.page);
    QUrl url(QStringLiteral("https://api.coverr.co/videos"));
    QUrlQuery q;
    if (!request.query.trimmed().isEmpty())
        q.addQueryItem(QStringLiteral("query"), request.query.trimmed().left(100));
    else
        q.addQueryItem(QStringLiteral("sort"), QStringLiteral("popularity"));
    q.addQueryItem(QStringLiteral("page"), QString::number(page - 1));
    q.addQueryItem(QStringLiteral("page_size"), QString::number(pageSize));
    q.addQueryItem(QStringLiteral("urls"), QStringLiteral("true")); // the file links, not just ids
    url.setQuery(q);
    QNetworkRequest r = makeRequest(url);
    r.setRawHeader("Authorization", "Bearer " + key.toUtf8());
    return getJson(r, [callback, page, pageSize](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        callback(parse(doc, page, pageSize), ProviderError::none());
    });
}

} // namespace dafin::assets
