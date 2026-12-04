#pragma once

#include "app/online/library/AssetProvider.h"

#include <QList>

#include <memory>

namespace dafin::assets {

// Free Music Archive. FMA's own API was retired, so Dafin searches an index of the FMA dataset
// (github.com/mdeff/fma: title, artist, genre, length, licence and, for some tracks, Echo Nest
// moods) built by tools/fma/build_fma_index.py and published as a release asset. The index is
// fetched once and kept in app data; searching it needs no network. Only tracks whose licence
// allows use in a video are in it (no ND, no "all rights reserved").
//
// The audio itself still comes from freemusicarchive.org: the track's page is read when a card is
// played or downloaded, and the file link found there is used (data-track-info JSON, a
// files.freemusicarchive.org link, or the page's download link).
class FreeMusicArchiveProvider : public AssetProvider
{
public:
    explicit FreeMusicArchiveProvider(ProviderContext *context);
    ~FreeMusicArchiveProvider() override;

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    RequestHandle getAssetDetails(const AssetItem &item, DetailsCallback callback) override;
    RequestHandle download(const AssetItem &item, DownloadSpecCallback callback) override;

    struct Track
    {
        QString id;
        QString title;
        QString artist;
        QString album;
        QStringList genres; // searchFilters() genre ids
        int seconds = 0;
        QString license;    // "CC BY 4.0"
        bool commercial = false;
        QStringList moods;  // searchFilters() mood ids; empty when FMA measured none
        QString path;       // page path under https://freemusicarchive.org/music/
        int listens = 0;
    };

    // Pure functions, unit-tested without the network.
    static QList<Track> parseIndex(const QByteArray &tsv);
    // Indices into `tracks` matching the query (every word in title, artist, album or a genre)
    // and the filters, best first: title matches, then artist, then the rest; most listened first
    // among equals and when nothing is typed.
    static QList<int> match(const QList<Track> &tracks, const QString &query, const QVariantMap &filters);
    static AssetItem toItem(const Track &track);
    // The audio file a track page links to (empty when none). `forDownload` prefers the page's
    // download link (full quality) over the streaming file.
    static QUrl audioFromPage(const QByteArray &html, bool forDownload);

    static QUrl indexUrl();
    static QString localIndexPath();

private:
    struct State;
    void ensureIndex(std::function<void(const ProviderError &)> ready);
    RequestHandle resolve(const AssetItem &item, bool forDownload, std::function<void(const QUrl &, const ProviderError &)> done);

    std::shared_ptr<State> m_state;
};

} // namespace dafin::assets
