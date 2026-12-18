#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

class DownloadCenter;
class MarketInstallRouter;
class MarketplaceManifest;
class StockInstaller;

namespace drift::mcp {

// Dafin: the Stock Media / Audio / Stickers panels' own providers (Internet Archive, NASA,
// Wikimedia Commons, Europeana, The Met, Smithsonian, Pixabay, Coverr, Freesound, …) for agents.
// They are not marketplace sources, so the market toolbox lists them as "library.<kind>" sources
// and hands every call for one of those to this bridge. An interface, so the market toolbox and
// its tests do not link the whole online asset library; McpLibrary.cpp is the real one.
class McpLibraryBridge
{
public:
    virtual ~McpLibraryBridge() = default;
    static bool owns(const QString &source) { return source.startsWith(QLatin1String("library.")); }

    // Source rows for market_status; `only` (a library.* id) returns that one row in full.
    virtual QJsonArray sources(const QString &only) = 0;
    virtual QJsonObject search(const QJsonObject &args) = 0;
    virtual QJsonObject item(const QJsonObject &args) = 0;
    // Downloads the thumbnail or preview into the cache. Returns its path and fills `meta`
    // ({source, id, what, mime, dur?}); on failure returns "" and fills `error`.
    virtual QString previewFile(const QJsonObject &args, QJsonObject *meta, QJsonObject *error) = 0;
    // Same contract as market_install: {job} without wait, {result:{asset, path}, job} with it.
    virtual QJsonObject install(const QJsonObject &args) = 0;
    virtual QJsonArray jobs() = 0;
    virtual bool hasJob(const QString &id) const = 0;
    virtual QJsonObject cancel(const QString &id) = 0;
    virtual QJsonObject retry(const QString &id) = 0;
    // import_url: a direct https link to a media file, downloaded into the media bin.
    virtual QJsonObject importUrl(const QJsonObject &args) = 0;
};

} // namespace drift::mcp

struct McpMarketContext
{
    MarketplaceManifest *manifest = nullptr;
    MarketInstallRouter *router = nullptr;
    DownloadCenter *downloads = nullptr;
    StockInstaller *stock = nullptr;
    // Dafin: optional; null in builds and tests without the online asset library.
    drift::mcp::McpLibraryBridge *library = nullptr;

    bool valid() const { return manifest && router && downloads && stock; }
};

namespace drift::mcp {

// The `market` toolbox: every marketplace source for agents. Listing goes through one
// MarketSourceBrowser per source, installs through the MarketInstallRouter, and the job list is
// the DownloadCenter. All of it is asynchronous over the network; these block on a nested event
// loop the way capture does, so one call returns the answer.
QJsonObject marketStatus(const McpMarketContext &ctx, const QJsonObject &args);
QJsonObject marketSearch(const McpMarketContext &ctx, const QJsonObject &args);
QJsonObject marketItem(const McpMarketContext &ctx, const QJsonObject &args);
QJsonObject marketResolve(const McpMarketContext &ctx, const QJsonObject &args);
// A raw MCP result carrying an image, or a plain payload when no image was asked for.
QJsonObject marketPreview(const McpMarketContext &ctx, const QJsonObject &args);
// Starts the install and, with wait, blocks until it ends. On success the reply carries
// `result` ({asset} | {prop} | {effect} | {theme} | {look} | {template}); the caller places it.
QJsonObject marketInstall(const McpMarketContext &ctx, const QJsonObject &args);
QJsonObject marketDownloads(const McpMarketContext &ctx, const QJsonObject &args);
QJsonObject marketCancelDownload(const McpMarketContext &ctx, const QString &id);
QJsonObject marketRetryDownload(const McpMarketContext &ctx, const QString &id);
QJsonObject marketOpen(const McpMarketContext &ctx, const QJsonObject &args);

} // namespace drift::mcp
