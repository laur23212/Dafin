#pragma once

#include "app/online/library/AssetProvider.h"

#include <QDateTime>

#include <utility>

namespace dafin::assets {

// Dafin Open Library: stickers and animated title templates (Lottie) whose licences allow
// redistribution — Dafin's own CC0 designs plus permissively licensed samples. The index is a
// JSON file published in the Dafin repository (updatable without a release) with a copy bundled
// in the app, so the panels work offline. No account.
//
// Index format (asset-library/index.json):
//   { "version": 1, "items": [ { "id", "kind": "sticker"|"title", "title", "tags", "file",
//     "license", "licenseUrl", "author", "authorUrl", "page", "editableText": bool,
//     "category" (optional; else taken from the id),
//     "categories" (optional list, or one string: further categories the item also belongs to) } ] }
// "file" is relative to the index URL. "tags" is a string or a list of strings. An item lists under
// every category it names ("category" is the main one, and the first of "categories" if "category"
// is missing); a library written with only "category" works as before.
class DafinLibraryProvider : public AssetProvider
{
public:
    explicit DafinLibraryProvider(ProviderContext *context, QUrl remoteIndex = defaultRemoteIndex());

    static QUrl defaultRemoteIndex();
    static QUrl bundledIndex() { return QUrl(QStringLiteral("qrc:/asset-library/index.json")); }

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;

    // Index → items (relative files resolved against `base`). Public for tests.
    static QList<AssetItem> parseIndex(const QJsonDocument &doc, const QUrl &base);
    static SearchPage filter(const QList<AssetItem> &all, const SearchRequest &request);
    // "classics" unless the id is one of the old chatgpt-<group>-… batch names; the textured set
    // and every newer entry set their own "category" in index.json (celebrations, nature, holidays,
    // ui, annotations, communication, objects, travel).
    static QString categoryForId(const QString &id);
    // SearchRequest::category "bundled" or "bundled/<category>": answered from the bundled index
    // alone, with no network.
    static bool isBundledRequest(const SearchRequest &request);
    // True when `category` is one of the item's categories (extra "categories"; items made before
    // that key existed fall back to the single "category").
    static bool itemInCategory(const AssetItem &item, const QString &category);

private:
    void ensureIndex(std::function<void()> then);
    void loadBundled();

    QUrl m_remoteIndex;
    QList<AssetItem> m_items;   // the bundled copy, replaced by the published index once fetched
    QList<AssetItem> m_bundled; // always the copy inside the app
    QDateTime m_loadedAt;
    QList<std::function<void()>> m_waiting;
};

} // namespace dafin::assets
