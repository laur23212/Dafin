#pragma once

#include "app/online/library/AssetProvider.h"

// Dafin: large public archives in Stock Media. Each has a section of its own in the panel
// (ProviderInfo::ownSection) so its many items never flood "All stock video". None needs a key.

namespace dafin::assets {

// Wikimedia Commons: freely licensed videos and photos through the MediaWiki API (search in the
// File: namespace, imageinfo for the file, its size and the licence from extmetadata). Commons
// refuses non-commercial licences, so everything here may be used commercially with credit.
// https://commons.wikimedia.org/wiki/Commons:API
class WikimediaCommonsProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;

    static SearchPage parse(const QJsonDocument &doc, AssetKind kind);
    // The 480p WebM Commons transcodes every video to, used as the hover preview.
    static QUrl transcodeUrl(const QUrl &original, int height);
};

// Internet Archive: Creative Commons and public-domain films and photos (advancedsearch, limited
// to items whose licence URL is a CC or public-domain one). Which file to fetch is read from the
// item's metadata at download time.
// https://archive.org/developers/
class InternetArchiveProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    RequestHandle download(const AssetItem &item, DownloadSpecCallback callback) override;

    static SearchPage parse(const QJsonDocument &doc, AssetKind kind, int page, int pageSize);
    // The file of an item's metadata worth downloading for `kind` ("" when none): an H.264 MP4
    // derivative before other video files, the original picture before resized copies.
    static QString pickFile(const QJsonDocument &metadata, AssetKind kind);
    static QString licenseName(const QString &licenseUrl);
};

// NASA Image and Video Library: NASA's photos and videos (images-api.nasa.gov). Generally not
// copyrighted in the US; NASA asks that its insignia not be used to imply endorsement. The full
// size file is read from the item's asset list at download time.
// https://images.nasa.gov/docs/images.nasa.gov_api_docs.pdf
class NasaProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    RequestHandle download(const AssetItem &item, DownloadSpecCallback callback) override;

    static SearchPage parse(const QJsonDocument &doc, AssetKind kind);
    // From an asset list (collection.json: an array of URLs), the file to download.
    static QUrl pickFile(const QJsonDocument &assets, AssetKind kind);
};

} // namespace dafin::assets
