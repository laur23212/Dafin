#include "app/online/library/providers/PolyHavenProvider.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QUrlQuery>

#include <algorithm>

namespace dafin::assets {

namespace {

constexpr int kHdri = 0;
constexpr int kTexture = 1;
constexpr int kModel = 2;

int resolutionNumber(const QString &key)
{
    // "4k" -> 4, "16k" -> 16; anything else -> 0
    QString digits = key.toLower();
    if (!digits.endsWith(QLatin1Char('k')))
        return 0;
    digits.chop(1);
    bool ok = false;
    const int n = digits.toInt(&ok);
    return ok ? n : 0;
}

QUrl urlOf(const QJsonValue &file)
{
    const QString u = file.toObject().value(QStringLiteral("url")).toString();
    // Only Poly Haven's own https addresses are followed.
    const QUrl url(u);
    return url.scheme() == QLatin1String("https") && !url.host().isEmpty() ? url : QUrl();
}

// Case-insensitive object member.
QJsonValue member(const QJsonObject &o, const QString &name)
{
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (it.key().compare(name, Qt::CaseInsensitive) == 0)
            return it.value();
    }
    return {};
}

QString titleCase(const QString &slugOrName)
{
    return slugOrName.simplified();
}

} // namespace

ProviderInfo PolyHavenProvider::info() const
{
    ProviderInfo i;
    i.id = QStringLiteral("polyhaven");
    i.name = QStringLiteral("Poly Haven");
    i.kinds = {AssetKind::Image, AssetKind::Model3d};
    i.description = QObject::tr("HDRIs, PBR textures and 3D models, all CC0. HDRIs make a 360° sky; models drop into the 3D tab.");
    i.license = QObject::tr("CC0 (public domain)");
    i.homepage = QUrl(QStringLiteral("https://polyhaven.com/"));
    i.attributionText = QObject::tr("Powered by Poly Haven");
    i.attributionUrl = QUrl(QStringLiteral("https://polyhaven.com/"));
    i.ownSection = true;
    i.filterIds = {QStringLiteral("commercial")};
    i.responseCacheSeconds = 3600;
    i.categories = {QVariantMap{{QStringLiteral("id"), QStringLiteral("hdris")}, {QStringLiteral("name"), QObject::tr("HDRIs")}},
                    QVariantMap{{QStringLiteral("id"), QStringLiteral("textures")}, {QStringLiteral("name"), QObject::tr("Textures")}}};
    return i;
}

SearchPage PolyHavenProvider::parseAssets(const QJsonObject &assets, AssetKind kind, const QString &category,
                                          const QString &query, int page, int pageSize)
{
    const QStringList words = query.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    struct Hit
    {
        AssetItem item;
        int downloads = 0;
    };
    QList<Hit> hits;
    for (auto it = assets.begin(); it != assets.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        const int type = o.value(QStringLiteral("type")).toInt(-1);
        if (type < 0)
            continue;
        const bool isModel = type == kModel;
        if (kind == AssetKind::Model3d ? !isModel : isModel)
            continue;
        if (!isModel && !category.isEmpty()
            && ((category == QLatin1String("hdris")) != (type == kHdri)))
            continue;
        const QString name = o.value(QStringLiteral("name")).toString();
        QStringList haystack{name.toLower(), it.key().toLower()};
        for (const QJsonValue &t : o.value(QStringLiteral("tags")).toArray())
            haystack << t.toString().toLower();
        for (const QJsonValue &c : o.value(QStringLiteral("categories")).toArray())
            haystack << c.toString().toLower();
        const QString all = haystack.join(QLatin1Char(' '));
        bool match = true;
        for (const QString &w : words)
            match = match && all.contains(w);
        if (!match)
            continue;

        AssetItem a;
        a.providerId = QStringLiteral("polyhaven");
        a.id = it.key();
        a.kind = isModel ? AssetKind::Model3d : AssetKind::Image;
        a.title = titleCase(name.isEmpty() ? it.key() : name);
        QStringList authors;
        const QJsonObject by = o.value(QStringLiteral("authors")).toObject();
        for (auto b = by.begin(); b != by.end(); ++b)
            authors << b.key();
        a.author = authors.join(QStringLiteral(", "));
        a.pageUrl = QUrl(QStringLiteral("https://polyhaven.com/a/") + it.key());
        // The thumbnail answer is a WebP unless asked otherwise, which Qt may not read.
        QUrl thumb(o.value(QStringLiteral("thumbnail_url")).toString());
        QUrlQuery tq(thumb);
        tq.removeAllQueryItems(QStringLiteral("width"));
        tq.removeAllQueryItems(QStringLiteral("height"));
        tq.removeAllQueryItems(QStringLiteral("format"));
        tq.addQueryItem(QStringLiteral("width"), QStringLiteral("480"));
        tq.addQueryItem(QStringLiteral("format"), QStringLiteral("jpg"));
        thumb.setQuery(tq);
        a.thumbnailUrl = thumb;
        a.license = QObject::tr("CC0 (public domain)");
        a.licenseUrl = QUrl(QStringLiteral("https://creativecommons.org/publicdomain/zero/1.0/"));
        a.attribution = QStringLiteral("\"%1\"%2, Poly Haven (CC0)")
                            .arg(a.title, a.author.isEmpty() ? QString() : QStringLiteral(" by ") + a.author);
        a.extra.insert(QStringLiteral("type"), type);
        a.extra.insert(QStringLiteral("maxResolution"), o.value(QStringLiteral("max_resolution")).toVariant());
        hits.append({a, o.value(QStringLiteral("download_count")).toInt()});
    }
    // Most downloaded first, name as the tiebreak so a page never shuffles between requests.
    std::sort(hits.begin(), hits.end(), [](const Hit &x, const Hit &y) {
        return x.downloads != y.downloads ? x.downloads > y.downloads : x.item.id < y.item.id;
    });
    SearchPage out;
    out.totalResults = hits.size();
    const int size = qMax(1, pageSize);
    const int from = (qMax(1, page) - 1) * size;
    for (int n = from; n < hits.size() && n < from + size; ++n)
        out.items.append(hits.at(n).item);
    out.hasMore = from + size < hits.size();
    return out;
}

QString PolyHavenProvider::pickResolution(const QStringList &available, const QString &wanted)
{
    if (available.contains(wanted, Qt::CaseInsensitive)) {
        for (const QString &a : available) {
            if (a.compare(wanted, Qt::CaseInsensitive) == 0)
                return a;
        }
    }
    const int want = resolutionNumber(wanted);
    QString below, above;
    int belowN = 0, aboveN = 1 << 20;
    for (const QString &a : available) {
        const int n = resolutionNumber(a);
        if (n <= 0)
            continue;
        if (n < want && n > belowN) {
            belowN = n;
            below = a;
        }
        if (n > want && n < aboveN) {
            aboveN = n;
            above = a;
        }
    }
    return !below.isEmpty() ? below : above;
}

bool PolyHavenProvider::chooseFiles(const QJsonObject &files, int type, QUrl *main, QString *extension,
                                    QList<QPair<QString, QUrl>> *companions, QString *why)
{
    const auto fail = [&](const QString &text) {
        if (why)
            *why = text;
        return false;
    };
    const auto keysOf = [](const QJsonObject &o) {
        QStringList k;
        for (auto it = o.begin(); it != o.end(); ++it)
            k << it.key();
        return k;
    };

    if (type == kHdri) {
        const QJsonObject hdri = files.value(QStringLiteral("hdri")).toObject();
        const QString res = pickResolution(keysOf(hdri), QStringLiteral("4k"));
        if (res.isEmpty())
            return fail(QObject::tr("Poly Haven lists no HDRI file for this item."));
        const QJsonObject formats = hdri.value(res).toObject();
        for (const char *fmt : {"hdr", "exr"}) { // .hdr is the smaller, simpler file
            const QUrl u = urlOf(member(formats, QLatin1String(fmt)));
            if (u.isValid()) {
                *main = u;
                *extension = QLatin1String(fmt);
                return true;
            }
        }
        return fail(QObject::tr("Poly Haven lists no .hdr or .exr file for this HDRI."));
    }

    if (type == kTexture) {
        // The colour map is the picture that looks like the material; the other maps are for 3D.
        QJsonObject maps;
        for (const char *name : {"Diffuse", "diff", "Color", "col"}) {
            const QJsonValue v = member(files, QLatin1String(name));
            if (v.isObject()) {
                maps = v.toObject();
                break;
            }
        }
        const QString res = pickResolution(keysOf(maps), QStringLiteral("4k"));
        if (res.isEmpty())
            return fail(QObject::tr("Poly Haven lists no colour map for this texture."));
        const QJsonObject formats = maps.value(res).toObject();
        for (const char *fmt : {"jpg", "png", "exr"}) {
            const QUrl u = urlOf(member(formats, QLatin1String(fmt)));
            if (u.isValid()) {
                *main = u;
                *extension = QLatin1String(fmt);
                return true;
            }
        }
        return fail(QObject::tr("Poly Haven lists no picture file for this texture."));
    }

    if (type == kModel) {
        const QJsonObject gltf = files.value(QStringLiteral("gltf")).toObject();
        const QString res = pickResolution(keysOf(gltf), QStringLiteral("2k"));
        if (res.isEmpty())
            return fail(QObject::tr("Poly Haven lists no glTF for this model."));
        const QJsonObject entry = gltf.value(res).toObject().value(QStringLiteral("gltf")).toObject();
        const QUrl u = urlOf(entry);
        if (!u.isValid())
            return fail(QObject::tr("Poly Haven lists no glTF for this model."));
        *main = u;
        *extension = QStringLiteral("gltf");
        const QJsonObject include = entry.value(QStringLiteral("include")).toObject();
        for (auto it = include.begin(); it != include.end(); ++it) {
            const QUrl c = urlOf(it.value());
            if (c.isValid())
                companions->append({it.key(), c});
        }
        std::sort(companions->begin(), companions->end(),
                  [](const QPair<QString, QUrl> &a, const QPair<QString, QUrl> &b) { return a.first < b.first; });
        return true;
    }
    return fail(QObject::tr("Dafin does not know this kind of Poly Haven item."));
}

RequestHandle PolyHavenProvider::search(const SearchRequest &request, SearchCallback callback)
{
    const AssetKind kind = request.kind == AssetKind::Model3d ? AssetKind::Model3d : AssetKind::Image;
    const QString query = request.query.trimmed().left(100);
    const QString category = request.category;
    const int page = request.page;
    const int size = request.pageSize;
    if (!m_catalogue.isEmpty()) {
        callback(parseAssets(m_catalogue, kind, category, query, page, size), ProviderError::none());
        return {};
    }
    return getJson(makeRequest(QUrl(QStringLiteral("https://api.polyhaven.com/assets?type=all"))),
                   [this, callback, kind, category, query, page, size](const QJsonDocument &doc, const ProviderError &error) {
                       if (!error.ok()) {
                           callback({}, error);
                           return;
                       }
                       m_catalogue = doc.object();
                       callback(parseAssets(m_catalogue, kind, category, query, page, size), ProviderError::none());
                   });
}

RequestHandle PolyHavenProvider::download(const AssetItem &item, DownloadSpecCallback callback)
{
    const int type = item.extra.value(QStringLiteral("type"), -1).toInt();
    return getJson(makeRequest(QUrl(QStringLiteral("https://api.polyhaven.com/files/") + QString::fromUtf8(QUrl::toPercentEncoding(item.id)))),
                   [this, item, type, callback](const QJsonDocument &doc, const ProviderError &error) {
                       if (!error.ok()) {
                           callback({}, error);
                           return;
                       }
                       QUrl main;
                       QString extension, why;
                       QList<QPair<QString, QUrl>> companions;
                       if (!chooseFiles(doc.object(), type, &main, &extension, &companions, &why)) {
                           callback({}, ProviderError::make(ProviderError::Code::NotFound, why));
                           return;
                       }
                       DownloadSpec spec = fileSpec(item, main);
                       spec.suggestedFileName = util::safeFileName(item.title) + QStringLiteral(" [") + item.id
                                                + QStringLiteral("].") + extension;
                       spec.companions = companions;
                       callback(spec, ProviderError::none());
                   });
}

QNetworkRequest PolyHavenProvider::getThumbnail(const AssetItem &item) const
{
    return makeRequest(item.thumbnailUrl);
}

} // namespace dafin::assets
