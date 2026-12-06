#include "app/online/library/providers/ModelProviders.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSettings>
#include <QUrlQuery>

#include <cmath>

namespace dafin::assets {

namespace {
QString str(const QJsonObject &o, const char *key)
{
    return o.value(QLatin1String(key)).toVariant().toString();
}

// Both APIs have been seen with either spelling of a field; take whichever is there.
QJsonValue field(const QJsonObject &o, const char *a, const char *b)
{
    const QJsonValue v = o.value(QLatin1String(a));
    return v.isUndefined() || v.isNull() ? o.value(QLatin1String(b)) : v;
}

QString ccLicenseName(const QString &slugOrLabel)
{
    static const QHash<QString, QString> names{
        {QStringLiteral("by"), QStringLiteral("CC BY 4.0")},        {QStringLiteral("by-sa"), QStringLiteral("CC BY-SA 4.0")},
        {QStringLiteral("by-nd"), QStringLiteral("CC BY-ND 4.0")},  {QStringLiteral("by-nc"), QStringLiteral("CC BY-NC 4.0")},
        {QStringLiteral("by-nc-sa"), QStringLiteral("CC BY-NC-SA 4.0")},
        {QStringLiteral("by-nc-nd"), QStringLiteral("CC BY-NC-ND 4.0")}, {QStringLiteral("cc0"), QStringLiteral("CC0 1.0")},
    };
    return names.value(slugOrLabel.toLower(), slugOrLabel);
}
} // namespace

QString CursorBook::cursorFor(const QString &query, int page, bool *known) const
{
    if (page <= 1) {
        *known = true;
        return {};
    }
    const QString key = query + QLatin1Char('|') + QString::number(page);
    *known = m_map->contains(key);
    return m_map->value(key);
}

void CursorBook::remember(const QString &query, int page, const QString &cursor)
{
    m_map->insert(query + QLatin1Char('|') + QString::number(page), cursor);
}

// ─── Sketchfab ───────────────────────────────────────────────────────────────────────────────

ProviderInfo SketchfabProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("sketchfab");
    i.name = QStringLiteral("Sketchfab");
    i.kinds = {AssetKind::Model3d};
    i.description = QObject::tr("Hundreds of thousands of downloadable 3D models, many under Creative Commons.");
    i.license = QObject::tr("Per model (mostly Creative Commons)");
    i.homepage = QUrl(QStringLiteral("https://sketchfab.com/3d-models?features=downloadable"));
    i.signupUrl = QUrl(QStringLiteral("https://sketchfab.com/settings/password"));
    i.attributionText = QObject::tr("Models from Sketchfab");
    i.attributionUrl = QUrl(QStringLiteral("https://sketchfab.com/"));
    i.accountUnlocksMore = true; // browsing is open; downloading needs the token
    i.fields = {{QStringLiteral("apiToken"), QObject::tr("API token"), true, false,
                 QObject::tr("Paste your Sketchfab API token")}};
    i.accountHint = QObject::tr("Browsing works without an account. To download, sign in on sketchfab.com, open "
                                "Settings > Password & API and copy your API token. Credit the author as the "
                                "model's licence asks; models marked NC are for non-commercial videos only.");
    i.filterIds = {QStringLiteral("commercial")};
    i.responseCacheSeconds = 3600;
    return i;
}

RequestHandle SketchfabProvider::authenticate(const QVariantMap &input, AuthCallback callback)
{
    const QString token = input.value(QStringLiteral("apiToken")).toString().trimmed();
    if (token.isEmpty()) {
        callback({}, ProviderError::make(ProviderError::Code::AuthRequired, QObject::tr("API token is required.")));
        return {};
    }
    // Searching works without a token, so prove it on the one call that needs it.
    QNetworkRequest r = makeRequest(QUrl(QStringLiteral("https://api.sketchfab.com/v3/me")));
    r.setRawHeader("Authorization", "Token " + token.toUtf8());
    RequestHandle handle;
    QNetworkReply *reply = context()->network()->get(r);
    handle.attach(reply);
    const auto cancelled = handle.flag();
    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, cancelled, token, callback]() {
        reply->deleteLater();
        if (*cancelled)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 401 || status == 403) {
            callback({}, ProviderError::make(ProviderError::Code::AuthExpired,
                                             QObject::tr("Sketchfab did not accept this API token."), status));
            return;
        }
        const Credentials creds{{QStringLiteral("apiToken"), token}};
        if (reply->error() != QNetworkReply::NoError) {
            // Offline or Sketchfab down: keep the token, say why it was not checked.
            callback(creds, ProviderError::make(ProviderError::Code::Offline,
                                                QObject::tr("Saved, but Sketchfab could not be reached to check it.")));
            return;
        }
        callback(creds, ProviderError::none());
    });
    return handle;
}

SearchPage SketchfabProvider::parse(const QJsonDocument &doc, QString *nextCursor)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    for (const QJsonValue &v : root.value(QStringLiteral("results")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString uid = str(o, "uid");
        if (uid.isEmpty())
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("sketchfab");
        a.id = uid;
        a.kind = AssetKind::Model3d;
        a.title = str(o, "name").simplified();
        const QJsonObject user = o.value(QStringLiteral("user")).toObject();
        a.author = str(user, "displayName");
        if (a.author.isEmpty())
            a.author = str(user, "username");
        a.authorUrl = QUrl(str(user, "profileUrl"));
        a.pageUrl = QUrl(str(o, "viewerUrl"));
        // The thumbnail nearest 400 px wide.
        double best = 1e9;
        for (const QJsonValue &t : o.value(QStringLiteral("thumbnails")).toObject().value(QStringLiteral("images")).toArray()) {
            const QJsonObject img = t.toObject();
            const double d = std::abs(img.value(QStringLiteral("width")).toDouble() - 400.0);
            if (d < best) {
                best = d;
                a.thumbnailUrl = QUrl(str(img, "url"));
            }
        }
        const QJsonValue lic = o.value(QStringLiteral("license"));
        const QString license = lic.isObject() ? str(lic.toObject(), "label") : lic.toString();
        a.license = license.isEmpty() ? QObject::tr("See the model page") : ccLicenseName(license);
        a.licenseUrl = QUrl(QStringLiteral("https://sketchfab.com/licenses"));
        a.attribution = QObject::tr("\"%1\" by %2 (Sketchfab), %3").arg(a.title, a.author, a.license);
        const QJsonObject glb = o.value(QStringLiteral("archives")).toObject().value(QStringLiteral("glb")).toObject();
        if (!glb.isEmpty())
            a.extra.insert(QStringLiteral("bytes"), glb.value(QStringLiteral("size")).toInteger());
        a.extra.insert(QStringLiteral("animated"), o.value(QStringLiteral("animationCount")).toInt() > 0);
        a.extra.insert(QStringLiteral("faces"), o.value(QStringLiteral("faceCount")).toInteger());
        out.items.append(a);
    }
    QString next;
    const QJsonValue cursors = root.value(QStringLiteral("cursors"));
    if (cursors.isObject())
        next = cursors.toObject().value(QStringLiteral("next")).toVariant().toString();
    if (next.isEmpty()) {
        const QString nextUrl = str(root, "next");
        if (!nextUrl.isEmpty())
            next = QUrlQuery(QUrl(nextUrl)).queryItemValue(QStringLiteral("cursor"), QUrl::FullyDecoded);
    }
    if (nextCursor)
        *nextCursor = next;
    out.hasMore = !next.isEmpty();
    return out;
}

RequestHandle SketchfabProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const QString typed = request.query.trimmed().left(100);
    const bool commercial = request.filters.value(QStringLiteral("commercial")).toBool();
    const QString bookKey = typed + (commercial ? QStringLiteral("|c") : QString());
    bool known = false;
    const QString cursor = m_cursors.cursorFor(bookKey, request.page, &known);
    if (!known) {
        callback({}, ProviderError::none());
        return {};
    }
    const int count = qBound(1, request.pageSize, 24);
    QUrl url(QStringLiteral("https://api.sketchfab.com/v3/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("type"), QStringLiteral("models"));
    q.addQueryItem(QStringLiteral("downloadable"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("count"), QString::number(count));
    if (!typed.isEmpty())
        q.addQueryItem(QStringLiteral("q"), typed);
    else
        q.addQueryItem(QStringLiteral("sort_by"), QStringLiteral("-likeCount"));
    if (commercial) // licences that allow commercial use
        for (const char *l : {"by", "by-sa", "by-nd", "cc0"})
            q.addQueryItem(QStringLiteral("license"), QString::fromLatin1(l));
    if (!cursor.isEmpty())
        q.addQueryItem(QStringLiteral("cursor"), cursor);
    url.setQuery(q);
    CursorBook book = m_cursors;
    const int page = qMax(1, request.page);
    return getJson(makeRequest(url), [callback, book, bookKey, page](const QJsonDocument &doc, const ProviderError &error) mutable {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        QString next;
        const SearchPage result = parse(doc, &next);
        if (!next.isEmpty())
            book.remember(bookKey, page + 1, next);
        callback(result, ProviderError::none());
    });
}

QUrl SketchfabProvider::glbUrl(const QJsonDocument &doc)
{
    return QUrl(str(doc.object().value(QStringLiteral("glb")).toObject(), "url"));
}

RequestHandle SketchfabProvider::download(const AssetItem &item, DownloadSpecCallback callback)
{
    const QString token = credentials().value(QStringLiteral("apiToken")).toString();
    if (token.isEmpty()) {
        callback({}, ProviderError::make(ProviderError::Code::AuthRequired,
                                         QObject::tr("To download from Sketchfab, add your API token in Settings > Asset Providers.")));
        return {};
    }
    QNetworkRequest r = makeRequest(QUrl(QStringLiteral("https://api.sketchfab.com/v3/models/%1/download").arg(item.id)));
    r.setRawHeader("Authorization", "Token " + token.toUtf8());
    return getJson(r, [this, item, callback](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            callback({}, error);
            return;
        }
        // The link is signed and lasts a few minutes: used at once, never stored.
        const QUrl glb = glbUrl(doc);
        if (!glb.isValid() || glb.isEmpty()) {
            callback({}, ProviderError::make(ProviderError::Code::NotFound,
                                             QObject::tr("Sketchfab offers this model only as a zipped glTF, which Dafin "
                                                         "can't read yet. Pick another model, or convert it to .glb.")));
            return;
        }
        DownloadSpec spec = fileSpec(item, glb);
        spec.suggestedFileName = util::safeFileName(item.title) + QStringLiteral(" [") + item.id + QStringLiteral("].glb");
        callback(spec, ProviderError::none());
    });
}

// ─── Poly Pizza ──────────────────────────────────────────────────────────────────────────────

ProviderInfo PolyPizzaProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("polypizza");
    i.name = QStringLiteral("Poly Pizza");
    i.kinds = {AssetKind::Model3d};
    i.description = QObject::tr("Thousands of free low-poly models: people, cars, buildings, trees, furniture.");
    i.license = QObject::tr("CC0 or CC BY (per model)");
    i.homepage = QUrl(QStringLiteral("https://poly.pizza/"));
    i.signupUrl = QUrl(QStringLiteral("https://poly.pizza/settings/api"));
    i.attributionText = QObject::tr("Models from Poly Pizza");
    i.attributionUrl = QUrl(QStringLiteral("https://poly.pizza/"));
    i.requiresAccount = true;
    i.fields = {{QStringLiteral("apiKey"), QObject::tr("API key"), true, false, QObject::tr("Paste your Poly Pizza API key")}};
    i.accountHint = QObject::tr("Create a free Poly Pizza account and copy your key from Settings > API.");
    i.filterIds = {QStringLiteral("commercial")}; // CC0 and CC BY both allow it
    i.responseCacheSeconds = 3600;
    return i;
}

QUrl PolyPizzaProvider::apiBase()
{
    const QString custom = QSettings().value(QStringLiteral("AssetProviders/polyPizzaApi")).toString();
    return QUrl(custom.isEmpty() ? QStringLiteral("https://api.poly.pizza/v1.1") : custom);
}

SearchPage PolyPizzaProvider::parse(const QJsonDocument &doc, int pageSize)
{
    SearchPage out;
    const QJsonObject root = doc.object();
    const QJsonArray results = field(root, "results", "Results").toArray();
    for (const QJsonValue &v : results) {
        const QJsonObject o = v.toObject();
        const QString id = field(o, "ID", "Id").toVariant().toString();
        const QString file = field(o, "Download", "download").toString();
        if (id.isEmpty() || file.isEmpty())
            continue;
        AssetItem a;
        a.providerId = QStringLiteral("polypizza");
        a.id = id;
        a.kind = AssetKind::Model3d;
        a.title = field(o, "Title", "title").toString().simplified();
        const QJsonObject creator = field(o, "Creator", "creator").toObject();
        a.author = field(creator, "Username", "username").toString();
        a.authorUrl = QUrl(field(creator, "PURL", "purl").toString());
        a.pageUrl = QUrl(QStringLiteral("https://poly.pizza/m/") + id);
        a.thumbnailUrl = QUrl(field(o, "Thumbnail", "thumbnail").toString());
        a.downloadUrl = QUrl(file);
        a.license = field(o, "Licence", "License").toString();
        if (a.license.isEmpty())
            a.license = QObject::tr("See the model page");
        a.licenseUrl = a.license.contains(QLatin1String("CC0"), Qt::CaseInsensitive)
                           ? QUrl(QStringLiteral("https://creativecommons.org/publicdomain/zero/1.0/"))
                           : QUrl(QStringLiteral("https://creativecommons.org/licenses/by/3.0/"));
        a.attribution = QObject::tr("\"%1\" by %2 (Poly Pizza), %3").arg(a.title, a.author, a.license);
        a.extra.insert(QStringLiteral("animated"), field(o, "Animated", "animated").toBool());
        a.extra.insert(QStringLiteral("faces"), field(o, "TriangleCount", "Tri Count").toVariant().toLongLong());
        out.items.append(a);
    }
    out.totalResults = field(root, "total", "Total").toInt(-1);
    // v1.1 pages by number and sends no cursor: a full page means there may be one more. The
    // count is of what the API sent, not of what was kept (a model with no file is skipped).
    out.hasMore = pageSize > 0 && results.size() >= pageSize;
    return out;
}

QUrl PolyPizzaProvider::searchUrl(const SearchRequest &request)
{
    const QString typed = request.query.trimmed().left(100);
    const int page = qMax(1, request.page);
    QUrl url = apiBase();
    url.setPath(url.path() + (typed.isEmpty() ? QStringLiteral("/search")
                                              : QStringLiteral("/search/") + QString(typed).replace(QLatin1Char('/'), QLatin1Char(' '))));
    QUrlQuery q;
    // Capitalised on purpose: the API ignores "limit" and "page" without saying so.
    q.addQueryItem(QStringLiteral("Limit"), QString::number(qBound(1, request.pageSize, 32)));
    if (page > 1)
        q.addQueryItem(QStringLiteral("Page"), QString::number(page - 1)); // the API counts from 0
    // With nothing typed the API refuses an unfiltered listing, so browse the CC0 models
    // (License 1 = CC0, 0 = CC BY), which need no credit either.
    if (typed.isEmpty())
        q.addQueryItem(QStringLiteral("License"), QStringLiteral("1"));
    url.setQuery(q);
    return url;
}

RequestHandle PolyPizzaProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const QString key = credentials().value(QStringLiteral("apiKey")).toString();
    if (key.isEmpty()) {
        callback({}, ProviderError::make(ProviderError::Code::AuthRequired,
                                         QObject::tr("Connect Poly Pizza in Settings to browse its models.")));
        return {};
    }
    QNetworkRequest r = makeRequest(searchUrl(request));
    r.setRawHeader("x-auth-token", key.toUtf8());
    const int pageSize = qBound(1, request.pageSize, 32);
    return getJson(r, [callback, pageSize](const QJsonDocument &doc, const ProviderError &error) {
        if (!error.ok()) {
            ProviderError shown = error;
            // A 404 here means the address is wrong, not that a model was removed (the generic
            // wording is for single items), so say what it is.
            if (error.code == ProviderError::Code::NotFound)
                shown = ProviderError::make(ProviderError::Code::BadResponse,
                                            QObject::tr("Poly Pizza did not recognise Dafin's search request. "
                                                        "Dafin may need an update."),
                                            error.httpStatus);
            callback({}, shown);
            return;
        }
        callback(parse(doc, pageSize), ProviderError::none());
    });
}

} // namespace dafin::assets
