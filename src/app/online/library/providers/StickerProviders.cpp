#include "app/online/library/providers/StickerProviders.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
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
