#pragma once

#include "app/online/library/AssetProvider.h"

// Dafin: sticker sources in the Stickers tab, each with a section of its own
// (ProviderInfo::ownSection), never mixed into "All stickers". Their items are pictures rather than
// Lotties, so each one carries extra.format ("svg" or "gif") for the card.

namespace dafin::assets {

// Iconify: 200,000+ open-source icons from 150+ sets, as SVG. No key. Each icon set has its own
// licence (MIT, Apache, CC BY, OFL…), given with the results. Monochrome icons are downloaded
// white so they show on video; Dafin can recolour any SVG afterwards.
// https://iconify.design/docs/api/
class IconifyProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;

    static SearchPage parse(const QJsonDocument &doc, int start, int pageSize);
};

// GIPHY stickers: animated GIFs with transparent backgrounds. Needs a free API key. Terms:
// "Powered by GIPHY" shown where the results are. The original GIF is downloaded.
// https://developers.giphy.com/docs/api
class GiphyProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;

    static SearchPage parse(const QJsonDocument &doc, int offset, int pageSize);
};

// DiceBear: avatars drawn from a name, as SVG, in 30 styles. No key, nothing to search: the text
// typed is the seed, and the grid shows that seed in every style (more seeds on later pages).
// Each style has its own licence (most CC BY 4.0 or CC0); the card says which.
// https://www.dicebear.com/integrations/http-api/
class DiceBearProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;

    // The items for one page, built locally (no network until the thumbnails load).
    static SearchPage makePage(const QString &seed, int page);
    static QStringList styles();
};

// LottieFiles has no public search API (its documented API is "coming soon" and it asks apps not
// to scrape the site), so its section explains how to bring an animation in: open the site, copy
// the Lottie JSON link, paste it in the box. Searching it returns nothing.
class LottieFilesProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
};

} // namespace dafin::assets
