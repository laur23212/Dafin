#pragma once

#include "app/online/library/AssetProvider.h"

#include <QHash>

#include <memory>

// Dafin: 3D model sources for the 3D tab. Both hand out binary glTF (.glb), the format Dafin's
// model clips read, so a download goes to Media and onto the timeline as a 3D Model clip.

namespace dafin::assets {

// Remembers the cursor each page of a search starts from, for APIs that page by cursor rather
// than by number. Shared with in-flight callbacks so a late answer never touches a dead provider.
class CursorBook
{
public:
    // "" for page 1, the remembered cursor for later pages, or null when that page was never
    // reached (the caller then reports no more results).
    QString cursorFor(const QString &query, int page, bool *known) const;
    void remember(const QString &query, int page, const QString &cursor);

private:
    std::shared_ptr<QHash<QString, QString>> m_map = std::make_shared<QHash<QString, QString>>();
};

// Sketchfab: downloadable models, many under Creative Commons. Searching needs nothing; a download
// needs the user's API token (sketchfab.com > Settings > Password & API), sent as "Token <t>".
// Only models offered as .glb are taken (Dafin does not read the zipped .gltf variant).
// https://sketchfab.com/developers/data-api/v3
class SketchfabProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;

    ProviderInfo info() const override;
    RequestHandle authenticate(const QVariantMap &input, AuthCallback callback) override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    RequestHandle download(const AssetItem &item, DownloadSpecCallback callback) override;

    static SearchPage parse(const QJsonDocument &doc, QString *nextCursor);
    // The .glb link from /models/{uid}/download ("" when the model has none).
    static QUrl glbUrl(const QJsonDocument &doc);

private:
    CursorBook m_cursors;
};

// Poly Pizza: thousands of free low-poly models (CC0 and CC BY). Needs a free API key, sent as
// X-Auth-Token. The API base can be changed with the setting AssetProviders/polyPizzaApi.
// https://poly.pizza/docs/api
class PolyPizzaProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;

    static SearchPage parse(const QJsonDocument &doc, QString *nextCursor);
    static QUrl apiBase();

private:
    CursorBook m_cursors;
};

} // namespace dafin::assets
