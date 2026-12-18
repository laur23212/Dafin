#include "app/mcp/tools/McpLibrary.h"

#include "app/mcp/protocol/McpJson.h"
#include "app/online/library/AssetProvider.h"
#include "app/online/library/AssetSearchService.h"
#include "app/online/library/DownloadManager.h"
#include "app/online/library/OnlineAssets.h"
#include "app/online/library/ProviderRegistry.h"
#include "core/base/CacheRoot.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QSaveFile>
#include <QTimer>

#include <functional>
#include <memory>

namespace drift::mcp {
namespace {

using namespace dafin::assets;

constexpr int kSearchWaitMs = 30000;
constexpr int kDetailsWaitMs = 20000;
constexpr int kPreviewWaitMs = 30000;
constexpr int kMaxDownloadWaitSeconds = 600;
constexpr int kMaxCachedItems = 400;

const QList<AssetKind> &allKinds()
{
    static const QList<AssetKind> kinds = {AssetKind::Video,   AssetKind::Image, AssetKind::Music,
                                           AssetKind::SoundEffect, AssetKind::Sticker, AssetKind::Title,
                                           AssetKind::Model3d};
    return kinds;
}

QString sourceId(AssetKind kind)
{
    return QStringLiteral("library.") + kindToString(kind);
}

QString sourceLabel(AssetKind kind)
{
    switch (kind) {
    case AssetKind::Video: return QStringLiteral("Stock video (Stock Media panel)");
    case AssetKind::Image: return QStringLiteral("Stock photos and images (Stock Media panel)");
    case AssetKind::Music: return QStringLiteral("Music (Audio panel)");
    case AssetKind::SoundEffect: return QStringLiteral("Sound effects (Audio panel)");
    case AssetKind::Sticker: return QStringLiteral("Stickers and Lottie (Stickers panel)");
    case AssetKind::Title: return QStringLiteral("Titles (Titles panel)");
    case AssetKind::Model3d: return QStringLiteral("3D models (3D panel)");
    }
    return {};
}

bool kindOf(const QString &source, AssetKind *kind)
{
    if (!McpLibraryBridge::owns(source))
        return false;
    bool ok = false;
    *kind = kindFromString(source.mid(8), &ok); // after "library."
    return ok && sourceId(*kind) == source;
}

// Pumps the event loop until `done` or the deadline (providers answer on this thread).
bool waitUntil(const std::function<bool()> &done, int timeoutMs)
{
    if (done())
        return true;
    QElapsedTimer clock;
    clock.start();
    QEventLoop loop;
    QTimer tick;
    tick.setInterval(25);
    QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
        if (done() || clock.elapsed() > timeoutMs)
            loop.quit();
    });
    tick.start();
    loop.exec();
    return done();
}

const char *errorCode(const ProviderError &e)
{
    switch (e.code) {
    case ProviderError::Code::RateLimited: return "rate_limited";
    case ProviderError::Code::AuthRequired:
    case ProviderError::Code::AuthExpired: return "auth_required";
    case ProviderError::Code::NotFound: return "not_found";
    case ProviderError::Code::Forbidden: return "forbidden";
    case ProviderError::Code::Cancelled: return "cancelled";
    default: return "market_error";
    }
}

QJsonObject providerError(const ProviderError &e, const QString &providerName)
{
    QJsonObject out = err(errorCode(e), providerName.isEmpty() ? e.message : providerName + QStringLiteral(": ") + e.message);
    if (e.retryAfterSeconds > 0)
        out.insert(QStringLiteral("retry_after"), e.retryAfterSeconds);
    return out;
}

struct Cached
{
    QString source;
    AssetItem item;
};

class LibraryBridge final : public McpLibraryBridge
{
public:
    explicit LibraryBridge(OnlineAssets *assets) : m_assets(assets)
    {
        // Every finished or failed download, remembered by key, so a caller that starts one and
        // then waits sees the answer even when it came back before the wait began (an item
        // already on disk is imported again at once).
        QObject::connect(m_assets, &OnlineAssets::downloaded, &m_guard, [this](const QString &key, const QString &binId) {
            m_finished.insert(key, {true, binId, QString()});
        });
        QObject::connect(m_assets, &OnlineAssets::downloadFailed, &m_guard, [this](const QString &key, const QString &message) {
            m_finished.insert(key, {false, QString(), message});
        });
    }

    QJsonArray sources(const QString &only) override
    {
        QJsonArray rows;
        for (AssetKind kind : allKinds()) {
            const QString id = sourceId(kind);
            if (!only.isEmpty() && only != id)
                continue;
            const QList<AssetProvider *> providers = registry()->providersFor(kind);
            if (providers.isEmpty())
                continue;
            const QList<AssetProvider *> usable = service()->usableProviders(kind);
            QJsonArray list;
            for (AssetProvider *p : providers) {
                const ProviderInfo i = p->info();
                if (i.userLibrary && only.isEmpty())
                    continue; // the user's own files: listed in full only
                list.append(providerRow(i, usable.contains(p), !only.isEmpty()));
            }
            QJsonObject row{{QStringLiteral("id"), id},
                            {QStringLiteral("kind"), QStringLiteral("library")},
                            {QStringLiteral("label"), sourceLabel(kind)},
                            {QStringLiteral("mediaKind"), kindToString(kind)},
                            {QStringLiteral("searchable"), true},
                            {QStringLiteral("canResolve"), false},
                            {QStringLiteral("quota"), false},
                            {QStringLiteral("providers"), list}};
            if (!only.isEmpty()) {
                row.insert(QStringLiteral("filters"), QJsonArray::fromVariantList(searchFilters(kind)));
                row.insert(QStringLiteral("hint"),
                           QStringLiteral("market_search({source, provider, q}) — provider \"*\" (default) asks every "
                                          "usable provider that is not own_section, like the panel's \"All\" row; "
                                          "own_section providers (Internet Archive, NASA, Wikimedia, museums) answer "
                                          "only when named. No quota. Install with market_install({source, id, wait, place})."));
            }
            rows.append(row);
        }
        return rows;
    }

    QJsonObject search(const QJsonObject &input) override
    {
        QJsonObject args = input;
        const bool more = args.value(QStringLiteral("more")).toBool();
        if (more) {
            if (m_last.isEmpty())
                return err("not_found", QStringLiteral("No earlier library search to continue"));
            const int nextPage = m_last.value(QStringLiteral("page")).toInt(1) + 1;
            args = m_last;
            args.insert(QStringLiteral("page"), nextPage);
        } else {
            const QString cursor = args.value(QStringLiteral("cursor")).toString();
            args.insert(QStringLiteral("page"), cursor.isEmpty() ? 1 : qMax(1, cursor.toInt()));
        }

        const QString source = args.value(QStringLiteral("source")).toString().trimmed();
        AssetKind kind;
        if (!kindOf(source, &kind))
            return err("not_found", QStringLiteral("Unknown source %1 — see market_status").arg(source));

        QString providerId = args.value(QStringLiteral("provider")).toString().trimmed();
        if (providerId.isEmpty())
            providerId = QStringLiteral("*");

        QList<AssetProvider *> providers;
        const QList<AssetProvider *> usable = service()->usableProviders(kind);
        if (providerId == QLatin1String("*")) {
            for (AssetProvider *p : usable) {
                const ProviderInfo i = p->info();
                if (!i.ownSection && i.browseHint.isEmpty() && !i.userLibrary)
                    providers.append(p);
            }
        } else {
            AssetProvider *p = registry()->provider(providerId);
            if (!p || !registry()->providersFor(kind).contains(p)) {
                QStringList ids;
                for (AssetProvider *q : registry()->providersFor(kind))
                    ids.append(q->info().id);
                return err("not_found", QStringLiteral("No provider %1 for %2 — one of: %3")
                                            .arg(providerId, source, ids.join(QStringLiteral(", "))));
            }
            const ProviderInfo i = p->info();
            if (!i.browseHint.isEmpty())
                return err("unsupported", QStringLiteral("%1 cannot be searched from Dafin (%2). Pass a direct file link to import_url instead.")
                                              .arg(i.name, i.browseHint));
            if (!usable.contains(p))
                return err("auth_required", QStringLiteral("%1 needs an account: the user connects it in Settings > Asset Providers").arg(i.name));
            providers.append(p);
        }
        if (providers.isEmpty())
            return err("not_found", QStringLiteral("No usable provider for %1 — see market_status({source:\"%1\"})").arg(source));

        SearchRequest request;
        request.query = args.value(QStringLiteral("q")).toString().trimmed();
        request.kind = kind;
        request.page = args.value(QStringLiteral("page")).toInt(1);
        request.pageSize = qBound(1, args.value(QStringLiteral("limit")).toInt(24), 50);
        request.category = args.value(QStringLiteral("category")).toString();
        request.filters = args.value(QStringLiteral("filters")).toObject().toVariantMap();

        struct Round
        {
            int pending = 0;
            QList<QList<AssetItem>> pages;
            bool hasMore = false;
            QStringList warnings;
            QJsonObject firstError;
        };
        const auto round = std::make_shared<Round>();
        round->pages.resize(providers.size());
        round->pending = int(providers.size());
        QList<RequestHandle> handles;
        for (int n = 0; n < providers.size(); ++n) {
            const QString name = providers.at(n)->info().name;
            handles.append(service()->search(providers.at(n)->info().id, request,
                                            [round, n, name](const SearchPage &page, const ProviderError &error) {
                if (error.ok()) {
                    round->pages[n] = page.items;
                    round->hasMore = round->hasMore || page.hasMore;
                } else if (error.code != ProviderError::Code::Cancelled) {
                    round->warnings.append(name + QStringLiteral(": ") + error.message);
                    if (round->firstError.isEmpty())
                        round->firstError = providerError(error, name);
                }
                --round->pending;
            }));
        }
        if (!waitUntil([round] { return round->pending <= 0; }, kSearchWaitMs)) {
            for (RequestHandle &h : handles)
                h.cancel();
            round->warnings.append(QStringLiteral("Some providers did not answer within %1 s").arg(kSearchWaitMs / 1000));
        }

        // Interleave, one item from each provider in turn, the way the panel's "All" grid does.
        QJsonArray items;
        int row = 0;
        bool any = true;
        while (any) {
            any = false;
            for (const QList<AssetItem> &page : round->pages) {
                if (row < page.size()) {
                    any = true;
                    remember(source, page.at(row));
                    items.append(compact(source, page.at(row)));
                }
            }
            ++row;
        }
        if (items.isEmpty() && !round->firstError.isEmpty() && round->warnings.size() >= providers.size())
            return round->firstError;

        m_last = args;
        m_last.remove(QStringLiteral("more"));
        m_last.remove(QStringLiteral("cursor"));
        QJsonObject out = ok({{QStringLiteral("source"), source},
                              {QStringLiteral("provider"), providerId},
                              {QStringLiteral("items"), items},
                              {QStringLiteral("n"), items.size()},
                              {QStringLiteral("page"), request.page},
                              {QStringLiteral("has_more"), round->hasMore}});
        if (round->hasMore)
            out.insert(QStringLiteral("next_cursor"), QString::number(request.page + 1));
        if (!round->warnings.isEmpty())
            out.insert(QStringLiteral("warnings"), QJsonArray::fromStringList(round->warnings));
        return out;
    }

    QJsonObject item(const QJsonObject &args) override
    {
        QJsonObject error;
        const Cached *cached = lookup(args, &error);
        if (!cached)
            return error;
        const QString source = cached->source;
        AssetItem detailed = cached->item;
        if (AssetProvider *p = registry()->provider(detailed.providerId)) {
            const auto done = std::make_shared<bool>(false);
            const auto result = std::make_shared<AssetItem>(detailed);
            RequestHandle handle = p->getAssetDetails(detailed, [done, result](const AssetItem &i, const ProviderError &e) {
                if (e.ok())
                    *result = i;
                *done = true;
            });
            if (waitUntil([done] { return *done; }, kDetailsWaitMs))
                detailed = *result;
            else
                handle.cancel();
            remember(source, detailed);
        }
        return ok({{QStringLiteral("item"), full(source, detailed)}});
    }

    QString previewFile(const QJsonObject &args, QJsonObject *meta, QJsonObject *error) override
    {
        const Cached *cached = lookup(args, error);
        if (!cached)
            return {};
        const AssetItem item = cached->item;
        const QString what = args.value(QStringLiteral("what")).toString(QStringLiteral("thumb"));
        const QUrl url = what == QLatin1String("thumb") ? item.thumbnailUrl : item.previewUrl;
        if (url.isEmpty()) {
            *error = err("not_found", QStringLiteral("Item %1 has no %2").arg(item.key(), what));
            return {};
        }
        AssetProvider *p = registry()->provider(item.providerId);
        QNetworkRequest request = p && what == QLatin1String("thumb") ? p->getThumbnail(item) : QNetworkRequest(url);
        if (request.rawHeader("User-Agent").isEmpty())
            request.setRawHeader("User-Agent", registry()->userAgent());

        QString mime;
        const QString path = fetch(request, &mime, error);
        if (path.isEmpty())
            return {};
        *meta = QJsonObject{{QStringLiteral("source"), cached->source}, {QStringLiteral("id"), item.key()},
                            {QStringLiteral("what"), what},             {QStringLiteral("path"), path},
                            {QStringLiteral("mime"), mime}};
        if (item.durationSeconds > 0)
            meta->insert(QStringLiteral("dur"), item.durationSeconds);
        return path;
    }

    QJsonObject install(const QJsonObject &args) override
    {
        QJsonObject error;
        const Cached *cached = lookup(args, &error);
        if (!cached)
            return error;
        const AssetItem item = cached->item;
        if (!item.downloadable)
            return err("bad_args", QStringLiteral("Item %1 is not downloadable%2")
                                       .arg(item.key(), item.downloadBlockedReason.isEmpty()
                                                            ? QString()
                                                            : QStringLiteral(": ") + item.downloadBlockedReason));
        const QString key = item.key();
        const QString state = m_assets->downloadState(key);
        if (state == QLatin1String("queued") || state == QLatin1String("downloading"))
            return err("conflict", QStringLiteral("Item %1 is already downloading — poll market_downloads").arg(key));
        m_finished.remove(key);
        m_assets->download(item.toVariant());
        return awaitDownload(key, item.title, args.value(QStringLiteral("wait")).toInt(0));
    }

    QJsonArray jobs() override
    {
        QJsonArray out;
        for (const QString &key : m_assets->downloads()->jobKeys())
            out.append(job(key, m_assets->downloads()->jobItem(key).title));
        return out;
    }

    bool hasJob(const QString &id) const override
    {
        return m_assets->downloads()->jobKeys().contains(id);
    }

    QJsonObject cancel(const QString &id) override
    {
        const QString state = m_assets->downloadState(id);
        if (state != QLatin1String("queued") && state != QLatin1String("downloading"))
            return err("conflict", QStringLiteral("Download %1 is not running (%2)").arg(id, state));
        const QString title = m_assets->downloads()->jobItem(id).title;
        m_assets->cancelDownload(id);
        return ok({{QStringLiteral("job"), job(id, title)}});
    }

    QJsonObject retry(const QString &id) override
    {
        if (m_assets->downloadState(id) != QLatin1String("failed"))
            return err("conflict", QStringLiteral("Download %1 has not failed").arg(id));
        const AssetItem item = m_assets->downloads()->jobItem(id);
        m_finished.remove(id);
        m_assets->download(item.toVariant());
        return ok({{QStringLiteral("job"), job(id, item.title)}});
    }

    QJsonObject importUrl(const QJsonObject &args) override
    {
        const QString url = args.value(QStringLiteral("url")).toString().trimmed();
        if (url.isEmpty())
            return err("bad_args", QStringLiteral("url required"));
        // Answers that arrive before the key is known (a link fetched earlier) land in m_finished.
        QString error;
        const QString key = m_assets->importLinkKey(url, &error);
        if (key.isEmpty())
            return err("bad_args", error);
        return awaitDownload(key, QFileInfo(QUrl(url).path()).completeBaseName(),
                             args.value(QStringLiteral("wait")).toInt(120));
    }

private:
    struct Finished
    {
        bool ok = false;
        QString asset;
        QString message;
    };

    ProviderRegistry *registry() const { return m_assets->registry(); }
    AssetSearchService *service() const { return m_assets->search(); }

    QJsonObject providerRow(const ProviderInfo &i, bool usable, bool full) const
    {
        QJsonObject row{{QStringLiteral("id"), i.id},
                        {QStringLiteral("label"), i.name},
                        {QStringLiteral("usable"), usable && i.browseHint.isEmpty()},
                        {QStringLiteral("own_section"), i.ownSection},
                        {QStringLiteral("license"), i.license}};
        if (i.requiresAccount || i.accountUnlocksMore)
            row.insert(QStringLiteral("account"),
                       m_assets->provider(i.id).value(QStringLiteral("state")).toString());
        if (i.nonCommercialOnly)
            row.insert(QStringLiteral("non_commercial_only"), true);
        if (!i.browseHint.isEmpty())
            row.insert(QStringLiteral("search"), false);
        if (!i.filterIds.isEmpty())
            row.insert(QStringLiteral("filters"), QJsonArray::fromStringList(i.filterIds));
        if (full) {
            row.insert(QStringLiteral("description"), i.description);
            if (!i.categories.isEmpty())
                row.insert(QStringLiteral("categories"), QJsonArray::fromVariantList(i.categories));
            if (!i.browseHint.isEmpty())
                row.insert(QStringLiteral("hint"), i.browseHint);
            if (!i.attributionText.isEmpty())
                row.insert(QStringLiteral("attribution"), i.attributionText);
        }
        return row;
    }

    QJsonObject compact(const QString &source, const AssetItem &item) const
    {
        QJsonObject out{{QStringLiteral("id"), item.key()},
                        {QStringLiteral("source"), source},
                        {QStringLiteral("provider"), item.providerId},
                        {QStringLiteral("title"), item.title},
                        {QStringLiteral("kind"), kindToString(item.kind)},
                        {QStringLiteral("installed"), !m_assets->downloadedPath(item.key()).isEmpty()}};
        if (!item.author.isEmpty())
            out.insert(QStringLiteral("by"), item.author);
        if (item.durationSeconds > 0)
            out.insert(QStringLiteral("dur"), item.durationSeconds);
        if (item.width > 0) {
            out.insert(QStringLiteral("w"), item.width);
            out.insert(QStringLiteral("h"), item.height);
        }
        if (!item.license.isEmpty())
            out.insert(QStringLiteral("license"), item.license);
        if (!item.downloadable)
            out.insert(QStringLiteral("downloadable"), false);
        if (!item.thumbnailUrl.isEmpty())
            out.insert(QStringLiteral("thumb"), item.thumbnailUrl.toString());
        if (!item.previewUrl.isEmpty())
            out.insert(QStringLiteral("preview"), item.previewUrl.toString());
        return out;
    }

    QJsonObject full(const QString &source, const AssetItem &item) const
    {
        QJsonObject out = compact(source, item);
        out.insert(QStringLiteral("install_state"), m_assets->downloadState(item.key()));
        const auto put = [&out](const char *key, const QString &value) {
            if (!value.isEmpty())
                out.insert(QString::fromLatin1(key), value);
        };
        put("web_url", item.pageUrl.toString());
        put("author_url", item.authorUrl.toString());
        put("license_url", item.licenseUrl.toString());
        put("attribution", item.attribution);
        put("download_blocked", item.downloadBlockedReason);
        put("path", m_assets->downloadedPath(item.key()));
        return out;
    }

    void remember(const QString &source, const AssetItem &item)
    {
        const QString key = item.key();
        m_order.removeOne(key);
        m_order.append(key);
        m_items.insert(key, {source, item});
        while (m_order.size() > kMaxCachedItems)
            m_items.remove(m_order.takeFirst());
    }

    const Cached *lookup(const QJsonObject &args, QJsonObject *error) const
    {
        const QString source = args.value(QStringLiteral("source")).toString().trimmed();
        const QString id = args.value(QStringLiteral("id")).toString().trimmed();
        if (source.isEmpty() || id.isEmpty()) {
            *error = err("bad_args", QStringLiteral("source and id required — an item from market_search"));
            return nullptr;
        }
        const auto it = m_items.constFind(id);
        if (it == m_items.constEnd()) {
            *error = err("not_found", QStringLiteral("Item %1 is not in a recent %2 search — run market_search first").arg(id, source));
            return nullptr;
        }
        return &it.value();
    }

    QJsonObject job(const QString &key, const QString &title) const
    {
        QString status = m_assets->downloadState(key);
        if (status == QLatin1String("none") && m_finished.contains(key))
            status = m_finished.value(key).ok ? QStringLiteral("done") : QStringLiteral("failed");
        QJsonObject out{{QStringLiteral("id"), key},
                        {QStringLiteral("kind"), QStringLiteral("library")},
                        {QStringLiteral("title"), title},
                        {QStringLiteral("status"), status},
                        {QStringLiteral("progress"), status == QLatin1String("done") ? 1.0 : m_assets->downloadProgress(key)},
                        {QStringLiteral("cancellable"), status == QLatin1String("queued") || status == QLatin1String("downloading")},
                        {QStringLiteral("retryable"), status == QLatin1String("failed")}};
        QString message = m_assets->downloadMessage(key);
        if (message.isEmpty())
            message = m_finished.value(key).message;
        if (status == QLatin1String("failed") && !message.isEmpty())
            out.insert(QStringLiteral("error"), message);
        return out;
    }

    QJsonObject awaitDownload(const QString &key, const QString &title, int waitArg)
    {
        const int waitSeconds = qBound(0, waitArg, kMaxDownloadWaitSeconds);
        if (waitSeconds > 0)
            waitUntil([this, key] { return m_finished.contains(key); }, waitSeconds * 1000);
        const QJsonObject info = job(key, title);
        if (!m_finished.contains(key)) {
            if (waitSeconds == 0)
                return ok({{QStringLiteral("job"), info}, {QStringLiteral("installed"), false}});
            QJsonObject out = err("install_timeout", QStringLiteral("Still %1 after %2 s — poll market_downloads")
                                                         .arg(info.value(QStringLiteral("status")).toString())
                                                         .arg(waitSeconds));
            out.insert(QStringLiteral("job"), info);
            return out;
        }
        const Finished done = m_finished.value(key);
        if (!done.ok) {
            QJsonObject out = err("download_failed", done.message);
            out.insert(QStringLiteral("job"), info);
            return out;
        }
        QJsonObject result;
        if (!done.asset.isEmpty())
            result.insert(QStringLiteral("asset"), done.asset);
        const QString path = m_assets->downloadedPath(key);
        if (!path.isEmpty())
            result.insert(QStringLiteral("path"), path);
        return ok({{QStringLiteral("result"), result}, {QStringLiteral("job"), info}});
    }

    QString fetch(const QNetworkRequest &request, QString *mime, QJsonObject *error) const
    {
        const QString url = request.url().toString();
        const QString dir = drift::cacheRoot() + QStringLiteral("/library-previews");
        const QString base = QString::fromLatin1(QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1).toHex());
        const QStringList hits = QDir(dir).entryList({base + QStringLiteral(".*")}, QDir::Files);
        if (!hits.isEmpty()) {
            const QString path = dir + QLatin1Char('/') + hits.first();
            *mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension).name();
            return path;
        }
        QPointer<QNetworkReply> reply = registry()->network()->get(request);
        if (!waitUntil([reply] { return !reply || reply->isFinished(); }, kPreviewWaitMs)) {
            if (reply) {
                reply->abort();
                reply->deleteLater();
            }
            *error = err("market_error", QStringLiteral("The preview did not download in time"));
            return {};
        }
        if (!reply) {
            *error = err("market_error", QStringLiteral("The preview request was dropped"));
            return {};
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status >= 400) {
            *error = err("market_error", QStringLiteral("Could not fetch the preview: %1").arg(reply->errorString()));
            reply->deleteLater();
            return {};
        }
        const QByteArray body = reply->readAll();
        *mime = QString::fromLatin1(reply->header(QNetworkRequest::ContentTypeHeader).toByteArray())
                    .section(QLatin1Char(';'), 0, 0).trimmed().toLower();
        reply->deleteLater();
        QString suffix = QMimeDatabase().mimeTypeForName(*mime).preferredSuffix();
        if (suffix.isEmpty())
            suffix = QFileInfo(request.url().path()).suffix();
        if (suffix.isEmpty())
            suffix = QStringLiteral("bin");
        if (mime->isEmpty() || *mime == QLatin1String("application/octet-stream"))
            *mime = QMimeDatabase().mimeTypeForFile(QStringLiteral("x.") + suffix, QMimeDatabase::MatchExtension).name();
        const QString path = dir + QLatin1Char('/') + base + QLatin1Char('.') + suffix;
        QDir().mkpath(dir);
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly) || out.write(body) != body.size() || !out.commit()) {
            *error = err("io_error", QStringLiteral("Could not write %1").arg(path));
            return {};
        }
        return path;
    }

    OnlineAssets *m_assets;
    QObject m_guard; // owns the signal connections; dies with the bridge
    QHash<QString, Cached> m_items;
    QStringList m_order;
    QHash<QString, Finished> m_finished;
    QJsonObject m_last;
};

} // namespace

std::unique_ptr<McpLibraryBridge> makeLibraryBridge(dafin::assets::OnlineAssets *assets)
{
    if (!assets)
        return {};
    return std::make_unique<LibraryBridge>(assets);
}

} // namespace drift::mcp
