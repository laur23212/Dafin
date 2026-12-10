#pragma once

// Value types shared by every part of the online asset system (providers, search, downloads,
// auth, the local asset database and the QML facade). Plain structs, copyable, no QObject.

#include <QDateTime>
#include <QList>
#include <QMap>
#include <QNetworkRequest>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

namespace dafin::assets {

// What a panel shows. One provider can serve several kinds.
// Dafin: Image (stock photos) and Model3d (.glb models for the 3D tab) were added after the first five.
enum class AssetKind { Video, Music, SoundEffect, Sticker, Title, Image, Model3d };

QString kindToString(AssetKind kind);
AssetKind kindFromString(const QString &text, bool *ok = nullptr);
QList<AssetKind> kindsFromStrings(const QStringList &list);

// One search result, normalised across providers. `key` = "<providerId>:<id>" is unique and
// stable; everything the UI, the download manager and the database need is here.
struct AssetItem
{
    QString providerId;
    QString id;
    AssetKind kind = AssetKind::Video;
    QString title;
    QString author;
    QUrl authorUrl;
    QUrl pageUrl;             // the item's page at the provider (attribution link)
    QUrl thumbnailUrl;        // still image; for audio a waveform image or cover art
    QUrl previewUrl;          // small video/audio for hover or play, or the Lottie JSON itself
    QUrl downloadUrl;         // may be empty when the provider resolves it in download()
    QString license;          // short name, e.g. "CC BY 4.0", "Pixabay Content License"
    QUrl licenseUrl;
    QString attribution;      // ready-made credit line when the provider gives one
    double durationSeconds = 0;
    int width = 0;
    int height = 0;
    bool downloadable = true; // false when the provider forbids download for this item
    QString downloadBlockedReason;
    QVariantMap extra;        // provider-specific fields kept for getAssetDetails()/download()

    QString key() const { return providerId + QLatin1Char(':') + id; }
    QVariantMap toVariant() const;
    static AssetItem fromVariant(const QVariantMap &map);
};

struct SearchRequest
{
    QString query;            // empty = the provider's popular/curated feed
    AssetKind kind = AssetKind::Video;
    int page = 1;             // 1-based
    int pageSize = 30;
    // Dafin: one of the provider's own sub-categories (ProviderInfo::categories), "group" or
    // "group/sub"; empty = everything. Providers without categories ignore it.
    QString category;
    // Dafin: filter values the user picked, keyed by ProviderInfo::filters ids (searchFilters()
    // lists the shared ones: "genre", "mood", "length", "commercial"). Empty = no filter. A
    // provider only ever receives filters it declared.
    QVariantMap filters;
};

// Dafin: the filters panels can show above a grid. Ids and option ids are shared by every
// provider, so "All music" can filter several sources at once.
//   [{id, name, type: "choice" | "toggle", options: [{id, name}]}]
QVariantList searchFilters(AssetKind kind);
// "length" option id -> seconds range; max 0 = no upper bound.
bool lengthRange(const QString &optionId, int *minSeconds, int *maxSeconds);

struct SearchPage
{
    QList<AssetItem> items;
    bool hasMore = false;
    int totalResults = -1;    // -1 = unknown
};

// Every failure a provider can report, mapped to one message the UI can show as it is.
struct ProviderError
{
    enum class Code {
        None,
        Offline,           // no network / DNS / connection refused
        Timeout,
        RateLimited,       // 429 or provider-specific quota; see retryAfterSeconds
        AuthRequired,      // provider needs an account/key that is not set
        AuthExpired,       // stored credentials were rejected (401/403)
        Forbidden,         // e.g. download not allowed for this item
        NotFound,
        ServiceUnavailable, // 5xx
        BadResponse,       // unparseable or unexpected JSON
        Cancelled,
        Storage,           // local disk / credential store
        Unknown
    };

    Code code = Code::None;
    QString message;          // short, user-facing
    int httpStatus = 0;
    int retryAfterSeconds = 0;

    bool ok() const { return code == Code::None; }
    static ProviderError none() { return {}; }
    static ProviderError make(Code code, QString message, int httpStatus = 0, int retryAfter = 0);
    QString codeName() const;
    QVariantMap toVariant() const;
};

// How a provider authenticates. The Settings page draws its form from `fields`.
struct AuthField
{
    QString id;               // e.g. "apiKey", "clientId"
    QString label;
    bool secret = true;       // masked input, stored in the secure store
    bool optional = false;
    QString placeholder;
};

struct ProviderInfo
{
    QString id;
    QString name;
    QList<AssetKind> kinds;
    QString description;      // one line in Settings
    QString license;          // default licence summary
    QUrl homepage;
    QUrl signupUrl;           // where the user gets a free key (opened only from Settings)
    QString attributionText;  // e.g. "Videos provided by Coverr" (required by some terms)
    QUrl attributionUrl;
    bool requiresAccount = false;    // no results at all without credentials
    bool accountUnlocksMore = false; // works anonymously; an account gives more
    bool supportsOAuth = false;      // has an interactive sign-in (beginOAuth/completeOAuth)
    bool supportsRegistration = false; // can create credentials in-app (Openverse)
    QList<AuthField> fields;
    QString accountHint;      // what the account is for, shown under the form
    int responseCacheSeconds = 600;  // Pixabay requires 24 h
    int thumbnailCacheSeconds = 24 * 3600;
    bool nonCommercialOnly = false;
    // Dafin: the user's own files (My Lotties, My sounds, imported titles). Listed first in
    // "All …", never cached, and their cards carry Save / Delete.
    bool userLibrary = false;
    // False when the source has no row of its own in the panel's sidebar and its items only
    // appear under "All …" (imported .mogrt titles).
    bool ownSidebarEntry = true;
    // Dafin: a source with a section of its own in the panel (Wikimedia Commons, Internet
    // Archive, NASA, the sticker sites): its row stands apart under a divider and its items are
    // never mixed into "All …", so a broad archive cannot flood the curated sources.
    bool ownSection = false;
    // Dafin: a source that cannot be searched from Dafin (LottieFiles has no public search API):
    // its section shows this text, a button to its site and the box for pasting a link.
    QString browseHint;
    // Dafin: ids from searchFilters() this provider honours. A filter the user set that a provider
    // does not list leaves that provider out of the results rather than ignoring the filter.
    QStringList filterIds;
    // Dafin: sub-categories the panel lists under the source's row (Dafin Sound Effects):
    // [{id, name, count, subs: [{id, name, count}]}]. A row searches with SearchRequest::category
    // = id, a chip under it with "id/subId".
    QVariantList categories;
};

// Credentials as stored (JSON in the secure store). Values are opaque to everyone but the
// provider that wrote them.
using Credentials = QVariantMap;

enum class ConnectionState {
    NotRequired,   // anonymous access works and nothing is stored
    NotConnected,  // provider needs (or offers) an account and none is stored
    Connected,
    Expired,       // stored credentials were rejected; user must reconnect
    Error          // last validation failed for another reason (offline…)
};
QString connectionStateToString(ConnectionState state);

// What the download manager fetches; resolved by the provider so each one can add auth
// headers, pick a rendition or refuse.
struct DownloadSpec
{
    QNetworkRequest request;
    QString suggestedFileName; // without directory; extension included when known
    qint64 expectedBytes = -1;
    // Dafin: files that belong with the main one and sit beside it, "<relative path>" -> URL (a glTF
    // model's .bin and textures). With any, the whole set goes into a folder named after the main
    // file, and the download counts as done once every one has arrived.
    QList<QPair<QString, QUrl>> companions;
};

} // namespace dafin::assets
