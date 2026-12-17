// Online asset system: provider parsers, credential storage, auth states, the search model,
// downloads and the local asset database. No network: providers are fed canned JSON or faked,
// downloads read local files through file:// URLs.

#include "app/online/library/AssetSearchService.h"
#include "app/online/library/AuthManager.h"
#include "app/online/library/DownloadManager.h"
#include "app/online/library/LocalAssetDatabase.h"
#include "app/online/library/ProviderRegistry.h"
#include "app/online/library/SecretStore.h"
#include "app/online/library/SessionFiles.h"
#include "app/online/library/providers/DafinLibraryProvider.h"
#include "app/online/library/providers/DafinSoundEffectsProvider.h"
#include "app/online/library/providers/CatalogProvider.h"
#include "app/online/library/providers/FreesoundProvider.h"
#include "app/online/library/providers/JamendoProvider.h"
#include "app/online/library/providers/OpenverseProvider.h"
#include "app/online/library/providers/PixabayProvider.h"
#include "app/online/library/providers/ArchiveProviders.h"
#include "app/online/library/providers/CoverrProvider.h"
#include "app/online/library/providers/ModelProviders.h"
#include "app/online/library/providers/StickerProviders.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUrlQuery>

#include "tst_onlineassets_fixtures.h"

using namespace dafin::assets;
using namespace fixtures;

namespace {

QJsonDocument json(const char *text)
{
    QJsonParseError e;
    QJsonDocument d = QJsonDocument::fromJson(QByteArray(text), &e);
    if (e.error != QJsonParseError::NoError)
        qFatal("bad test JSON: %s", qPrintable(e.errorString()));
    return d;
}

// A provider whose answers the test scripts.
class FakeProvider : public AssetProvider
{
public:
    FakeProvider(ProviderContext *ctx, QString id, QList<AssetKind> kinds, bool requiresAccount = false)
        : AssetProvider(ctx), m_id(std::move(id)), m_kinds(std::move(kinds)), m_requires(requiresAccount) {}

    ProviderInfo info() const override
    {
        ProviderInfo i;
        i.id = m_id;
        i.name = m_id.toUpper();
        i.kinds = m_kinds;
        i.requiresAccount = m_requires;
        if (m_requires)
            i.fields = {{QStringLiteral("apiKey"), QStringLiteral("API key"), true, false, {}}};
        i.responseCacheSeconds = 600;
        i.ownSection = ownSection;
        i.filterIds = filterIds;
        return i;
    }
    RequestHandle search(const SearchRequest &r, SearchCallback cb) override
    {
        ++calls;
        lastFilters = r.filters;
        if (m_requires && credentials().value(QStringLiteral("apiKey")).toString() != QLatin1String("good")) {
            cb({}, ProviderError::make(credentials().isEmpty() ? ProviderError::Code::AuthRequired
                                                               : ProviderError::Code::AuthExpired, QStringLiteral("bad key"), 401));
            return {};
        }
        if (nextError.code != ProviderError::Code::None) {
            const ProviderError e = nextError;
            nextError = {};
            cb({}, e);
            return {};
        }
        SearchPage p;
        for (int i = 0; i < r.pageSize && (r.page - 1) * r.pageSize + i < total; ++i) {
            AssetItem a;
            a.providerId = m_id;
            a.id = QString::number((r.page - 1) * r.pageSize + i);
            a.kind = r.kind;
            a.title = m_id + a.id;
            a.downloadUrl = downloadUrl;
            p.items.append(a);
        }
        p.hasMore = r.page * r.pageSize < total;
        cb(p, ProviderError::none());
        return {};
    }

    int total = 5;
    int calls = 0;
    QUrl downloadUrl;
    ProviderError nextError;
    bool ownSection = false;
    QStringList filterIds;
    QVariantMap lastFilters;

private:
    QString m_id;
    QList<AssetKind> m_kinds;
    bool m_requires;
};

// A provider that answers only when the test says so, like one still waiting on the network.
class SlowProvider : public AssetProvider
{
public:
    explicit SlowProvider(ProviderContext *ctx) : AssetProvider(ctx) {}

    ProviderInfo info() const override
    {
        ProviderInfo i;
        i.id = QStringLiteral("slow");
        i.name = QStringLiteral("Slow");
        i.kinds = {AssetKind::Sticker};
        return i;
    }
    RequestHandle search(const SearchRequest &, SearchCallback cb) override
    {
        RequestHandle handle;
        waiting.append({handle.flag(), std::move(cb)});
        return handle;
    }
    void answerAll()
    {
        const auto pending = std::exchange(waiting, {});
        for (const Waiting &w : pending) {
            if (!*w.cancelled)
                w.callback({}, ProviderError::none());
        }
    }

    struct Waiting
    {
        std::shared_ptr<bool> cancelled;
        SearchCallback callback;
    };
    QList<Waiting> waiting;
};

} // namespace

class TstOnlineAssets : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("DafinTest"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_onlineassets"));
    }

    // ─── parsers ─────────────────────────────────────────────────────────────────────────────

    void pixabayFallsBackToMediumAndPages()
    {
        const SearchPage p = PixabayProvider::parse(json(kPixabayPage), 1, 2);
        QCOMPARE(p.items.size(), 1);
        QCOMPARE(p.items.first().downloadUrl.toString(), QStringLiteral("https://p/m.mp4"));
        QCOMPARE(p.items.first().title, QStringLiteral("Sea, waves, beach"));
        QCOMPARE(p.items.first().thumbnailUrl.toString(), QStringLiteral("https://p/t.jpg"));
        QVERIFY(p.hasMore); // 1*2 < 3
        QVERIFY(!PixabayProvider::parse(json(kPixabayEmpty), 1, 2).hasMore);
    }

    void freesoundLicencesAndNames()
    {
        QCOMPARE(FreesoundProvider::licenseName(QStringLiteral("http://creativecommons.org/publicdomain/zero/1.0/")), QStringLiteral("CC0 1.0"));
        QCOMPARE(FreesoundProvider::licenseName(QStringLiteral("https://creativecommons.org/licenses/by/4.0/")), QStringLiteral("CC BY 4.0"));
        QCOMPARE(FreesoundProvider::licenseName(QStringLiteral("https://creativecommons.org/licenses/by-nc/4.0/")), QStringLiteral("CC BY-NC 4.0"));
        const SearchPage p = FreesoundProvider::parse(json(kFreesoundPage));
        QCOMPARE(p.items.size(), 1);
        QCOMPARE(p.items.first().title, QStringLiteral("door slam"));
        QCOMPARE(p.items.first().downloadUrl.toString(), QStringLiteral("https://f/hq.mp3"));
        QCOMPARE(p.items.first().thumbnailUrl.toString(), QStringLiteral("https://f/w.png"));
        QVERIFY(p.hasMore);
    }

    void jamendoRespectsDownloadPermission()
    {
        ProviderError error;
        const SearchPage p = JamendoProvider::parse(json(kJamendoPage), 2, &error);
        QVERIFY(error.ok());
        QCOMPARE(p.items.size(), 2);
        QVERIFY(p.items.at(0).downloadable);
        QCOMPARE(p.items.at(0).license, QStringLiteral("CC BY-SA"));
        QVERIFY(!p.items.at(1).downloadable);
        QVERIFY(!p.items.at(1).downloadBlockedReason.isEmpty());
        QCOMPARE(p.items.at(1).durationSeconds, 90.0);

        JamendoProvider::parse(json(kJamendoFailed), 2, &error);
        QCOMPARE(error.code, ProviderError::Code::AuthExpired);
    }

    void openverseConvertsDurationAndLicence()
    {
        const SearchPage p = OpenverseProvider::parse(json(kOpenversePage),
            AssetKind::SoundEffect);
        QCOMPARE(p.items.size(), 1);
        QCOMPARE(p.items.first().durationSeconds, 61.5);
        QCOMPARE(p.items.first().license, QStringLiteral("CC BY 4.0"));
        QVERIFY(p.items.first().attribution.contains(QLatin1String("Kim")));
        QVERIFY(p.hasMore);
    }

    void dafinLibraryIndexResolvesAndFilters()
    {
        const QList<AssetItem> items = DafinLibraryProvider::parseIndex(json(kDafinIndex), QUrl(QStringLiteral("qrc:/asset-library/index.json")));
        QCOMPARE(items.size(), 3);
        QCOMPARE(items.at(0).downloadUrl.toString(), QStringLiteral("qrc:/asset-library/stickers/heart.json"));
        QCOMPARE(items.at(2).downloadUrl.toString(), QStringLiteral("https://raw.example/wave.json"));
        QVERIFY(items.at(1).extra.value(QStringLiteral("editableText")).toBool());
        QVERIFY(items.at(0).attribution.isEmpty());       // CC0 needs no credit
        QVERIFY(!items.at(2).attribution.isEmpty());      // Apache-2.0 keeps one

        SearchRequest r;
        r.kind = AssetKind::Sticker;
        r.pageSize = 1;
        SearchPage page = DafinLibraryProvider::filter(items, r);
        QCOMPARE(page.items.size(), 1);
        QVERIFY(page.hasMore);
        r.query = QStringLiteral("love");
        page = DafinLibraryProvider::filter(items, r);
        QCOMPARE(page.items.size(), 1);
        QCOMPARE(page.items.first().id, QStringLiteral("heart"));
    }

    void dafinLibraryGroupsAndBundledRequests()
    {
        QCOMPARE(DafinLibraryProvider::categoryForId(QStringLiteral("chatgpt-arrow-arc-turn")), QStringLiteral("arrows"));
        QCOMPARE(DafinLibraryProvider::categoryForId(QStringLiteral("chatgpt-x-seal-x")), QStringLiteral("marks"));
        QCOMPARE(DafinLibraryProvider::categoryForId(QStringLiteral("chatgpt-weather-rain-cloud")), QStringLiteral("weather"));
        QCOMPARE(DafinLibraryProvider::categoryForId(QStringLiteral("heart-pop")), QStringLiteral("classics"));
        QCOMPARE(DafinLibraryProvider::categoryForId(QStringLiteral("chatgpt-unknown-thing")), QStringLiteral("classics"));

        SearchRequest r;
        QVERIFY(!DafinLibraryProvider::isBundledRequest(r));
        r.category = QStringLiteral("bundled");
        QVERIFY(DafinLibraryProvider::isBundledRequest(r));
        r.category = QStringLiteral("bundled/nature");
        QVERIFY(DafinLibraryProvider::isBundledRequest(r));
        r.category = QStringLiteral("bundledX");
        QVERIFY(!DafinLibraryProvider::isBundledRequest(r));

        // The real library: every sticker lands in a known group, and a group narrows the list.
        QFile f(QStringLiteral(DAFIN_SOURCE_DIR "/asset-library/index.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QList<AssetItem> items = DafinLibraryProvider::parseIndex(
            QJsonDocument::fromJson(f.readAll()), QUrl::fromLocalFile(QStringLiteral(DAFIN_SOURCE_DIR "/asset-library/index.json")));
        const QSet<QString> known = {QStringLiteral("celebrations"), QStringLiteral("nature"), QStringLiteral("holidays"),
                                     QStringLiteral("ui"), QStringLiteral("annotations"), QStringLiteral("communication"),
                                     QStringLiteral("objects"), QStringLiteral("travel"), QStringLiteral("classics"),
                                     QStringLiteral("flat-progress-loading"),
                                     QStringLiteral("flat-comic-emphasis"),
                                     QStringLiteral("flat-warnings-alerts"),
                                     QStringLiteral("flat-speech-bubbles"),
                                     QStringLiteral("flat-social-communication"),
                                     QStringLiteral("flat-numbers"),
                                     QStringLiteral("flat-interface-actions"),
                                     QStringLiteral("flat-celebrations"),
                                     QStringLiteral("flat-status-indicators"),
                                     QStringLiteral("flat-stars-sparkles"),
                                     QStringLiteral("flat-ideas-inspiration"),
                                     QStringLiteral("flat-education-money"),
                                     QStringLiteral("flat-travel-weather"),
                                     QStringLiteral("flat-stamps"),
                                     QStringLiteral("flat-food-drink"),
                                     QStringLiteral("flat-time")};
        int stickers = 0;
        for (const AssetItem &a : items) {
            if (a.kind != AssetKind::Sticker)
                continue;
            ++stickers;
            QVERIFY2(known.contains(a.extra.value(QStringLiteral("category")).toString()), qPrintable(a.id));
            for (const QString &c : a.extra.value(QStringLiteral("categories")).toStringList())
                QVERIFY2(known.contains(c), qPrintable(a.id + QLatin1Char(' ') + c));
        }
        r = SearchRequest();
        r.kind = AssetKind::Sticker;
        r.pageSize = 500;
        QCOMPARE(DafinLibraryProvider::filter(items, r).items.size(), stickers);
        r.category = QStringLiteral("bundled");
        QCOMPARE(DafinLibraryProvider::filter(items, r).items.size(), stickers);
        r.category = QStringLiteral("bundled/nature");
        const SearchPage nature = DafinLibraryProvider::filter(items, r);
        QVERIFY(nature.items.size() > 0 && nature.items.size() < stickers);
        // A group lists every item that names it, as its main category or as a further one.
        for (const AssetItem &a : nature.items)
            QVERIFY2(DafinLibraryProvider::itemInCategory(a, QStringLiteral("nature")), qPrintable(a.id));
        // A category that is not ours (another provider's group) is still ignored.
        r.category = QStringLiteral("air");
        QCOMPARE(DafinLibraryProvider::filter(items, r).items.size(), stickers);
    }

    // An item may belong to several categories and carry its tags as a list. The old single
    // "category" string and the tags string keep working.
    void dafinLibraryItemsCanHaveSeveralCategoriesAndTags()
    {
        const char index[] = R"({"version":1,"items":[
            {"id":"a","kind":"sticker","title":"Star","tags":["gold star","award"],"category":"classics",
             "categories":["celebrations","annotations"],"file":"stickers/a.json"},
            {"id":"b","kind":"sticker","title":"Bell","tags":"alert ring","categories":["ui","communication"],
             "file":"stickers/b.json"},
            {"id":"c","kind":"sticker","title":"Old style","tags":"plain","category":"nature","file":"stickers/c.json"},
            {"id":"d","kind":"sticker","title":"One string","categories":"travel,holidays","file":"stickers/d.json"},
            {"id":"heart-pop","kind":"sticker","title":"No category","file":"stickers/e.json"}]})";
        const QList<AssetItem> items = DafinLibraryProvider::parseIndex(
            QJsonDocument::fromJson(index), QUrl(QStringLiteral("qrc:/asset-library/index.json")));
        QCOMPARE(items.size(), 5);

        // The main category is "category", else the first of "categories", else the one from the id.
        QCOMPARE(items.at(0).extra.value(QStringLiteral("category")).toString(), QStringLiteral("classics"));
        QCOMPARE(items.at(0).extra.value(QStringLiteral("categories")).toStringList(),
                 (QStringList{QStringLiteral("classics"), QStringLiteral("celebrations"), QStringLiteral("annotations")}));
        QCOMPARE(items.at(1).extra.value(QStringLiteral("category")).toString(), QStringLiteral("ui"));
        QCOMPARE(items.at(2).extra.value(QStringLiteral("categories")).toStringList(), (QStringList{QStringLiteral("nature")}));
        QCOMPARE(items.at(3).extra.value(QStringLiteral("categories")).toStringList(),
                 (QStringList{QStringLiteral("travel"), QStringLiteral("holidays")}));
        QCOMPARE(items.at(4).extra.value(QStringLiteral("category")).toString(), QStringLiteral("classics"));

        // Tags as a list become one searchable string; a tag may be a phrase.
        QCOMPARE(items.at(0).extra.value(QStringLiteral("tags")).toString(), QStringLiteral("gold star award"));
        QCOMPARE(items.at(1).extra.value(QStringLiteral("tags")).toString(), QStringLiteral("alert ring"));

        SearchRequest r;
        r.kind = AssetKind::Sticker;
        r.pageSize = 50;
        r.category = QStringLiteral("bundled/celebrations");
        SearchPage page = DafinLibraryProvider::filter(items, r);
        QCOMPARE(page.items.size(), 1);
        QCOMPARE(page.items.first().id, QStringLiteral("a"));
        r.category = QStringLiteral("bundled/classics"); // main category and the id-derived default
        QCOMPARE(DafinLibraryProvider::filter(items, r).items.size(), 2);
        r.category = QStringLiteral("bundled/communication");
        QCOMPARE(DafinLibraryProvider::filter(items, r).items.first().id, QStringLiteral("b"));
        r.category = QStringLiteral("bundled/holidays");
        QCOMPARE(DafinLibraryProvider::filter(items, r).items.first().id, QStringLiteral("d"));
        r.category = QStringLiteral("bundled/nature"); // an item is not in a category it does not list
        QCOMPARE(DafinLibraryProvider::filter(items, r).items.size(), 1);
        r.category = QStringLiteral("bundled");
        QCOMPARE(DafinLibraryProvider::filter(items, r).items.size(), 5);

        // Search sees every tag, also inside a category.
        r.category = QStringLiteral("bundled/annotations");
        r.query = QStringLiteral("gold award");
        QCOMPARE(DafinLibraryProvider::filter(items, r).items.size(), 1);
        r.query = QStringLiteral("ring");
        QCOMPARE(DafinLibraryProvider::filter(items, r).items.size(), 0);
    }

    void bundledLibraryIsValid()
    {
        // The generated library shipped in the app: every entry parses and points at a real file.
        QFile f(QStringLiteral(DAFIN_SOURCE_DIR "/asset-library/index.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        const QList<AssetItem> items = DafinLibraryProvider::parseIndex(doc, QUrl::fromLocalFile(QStringLiteral(DAFIN_SOURCE_DIR "/asset-library/index.json")));
        int local = 0;
        for (const AssetItem &a : items) {
            if (!a.downloadUrl.isLocalFile())
                continue;
            ++local;
            QFile lottie(a.downloadUrl.toLocalFile());
            QVERIFY2(lottie.open(QIODevice::ReadOnly), qPrintable(a.id));
            QVERIFY2(DownloadManager::looksLikeLottie(lottie.readAll()), qPrintable(a.id));
        }
        QVERIFY(local >= 10);
    }

    // The bundled sound effects (Audio › Online › Dafin Sound Effects): every entry is an Ogg file
    // that reaches the cache under its own name, the sidebar groups and chips cover them all, and
    // a category or a search narrows the grid.
    void bundledSoundEffectsAreUsable()
    {
        QTemporaryDir cache;
        QDir(cache.path()).mkpath(QStringLiteral("old-version/whooshes")); // an earlier library's copy
        QNetworkAccessManager net;
        AuthManager auth(SecretStore::createFileStore(cache.path() + QStringLiteral("/secrets")));
        ProviderRegistry registry(&net, &auth);
        DafinSoundEffectsProvider sfx(&registry, QStringLiteral(DAFIN_SOURCE_DIR "/asset-library/sound-effects"),
                                      cache.path());

        const ProviderInfo info = sfx.info();
        QCOMPARE(info.kinds, QList<AssetKind>{AssetKind::SoundEffect});
        QVERIFY(!info.requiresAccount);
        QVERIFY(info.categories.size() >= 5);

        SearchRequest all;
        all.kind = AssetKind::SoundEffect;
        all.pageSize = 1000;
        SearchPage page;
        sfx.search(all, [&](const SearchPage &p, const ProviderError &e) { QVERIFY(e.ok()); page = p; });
        QVERIFY(page.items.size() >= 300);
        QVERIFY(!QFileInfo::exists(cache.path() + QStringLiteral("/old-version")));

        QSet<QString> files, ids;
        for (const AssetItem &a : page.items) {
            QVERIFY2(a.downloadUrl.isLocalFile(), qPrintable(a.id));
            QFile f(a.downloadUrl.toLocalFile());
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(a.id));
            QCOMPARE(f.read(4), QByteArray("OggS"));
            QVERIFY2(QFileInfo(f.fileName()).completeBaseName() == util::safeFileName(a.title), qPrintable(a.id));
            QCOMPARE(QFileInfo(f.fileName()).suffix(), QStringLiteral("ogg")); // what Media imports
            QVERIFY(a.durationSeconds > 0.0 && a.durationSeconds < 10.0);
            QVERIFY(a.extra.value(QStringLiteral("peaks")).toList().size() > 10);
            QVERIFY(a.attribution.isEmpty());
            files.insert(a.downloadUrl.toLocalFile());
            ids.insert(a.id);
        }
        QCOMPARE(files.size(), page.items.size());
        QCOMPARE(ids.size(), page.items.size());

        int counted = 0;
        for (const QVariant &g : info.categories) {
            const QVariantMap group = g.toMap();
            SearchRequest r = all;
            r.category = group.value(QStringLiteral("id")).toString();
            const SearchPage inGroup = DafinSoundEffectsProvider::filter(page.items, r);
            QCOMPARE(inGroup.items.size(), group.value(QStringLiteral("count")).toInt());
            counted += int(inGroup.items.size());
            for (const QVariant &s : group.value(QStringLiteral("subs")).toList()) {
                r.category = group.value(QStringLiteral("id")).toString() + QLatin1Char('/')
                           + s.toMap().value(QStringLiteral("id")).toString();
                QCOMPARE(DafinSoundEffectsProvider::filter(page.items, r).items.size(),
                         s.toMap().value(QStringLiteral("count")).toInt());
            }
        }
        QCOMPARE(counted, page.items.size());

        // Search: tags and names, title matches first; a category narrows it.
        SearchRequest q = all;
        q.query = QStringLiteral("bell");
        const SearchPage bells = DafinSoundEffectsProvider::filter(page.items, q);
        QVERIFY(bells.items.size() >= 3);
        QVERIFY(bells.items.first().title.contains(QLatin1String("Bell"), Qt::CaseInsensitive));
        q.query = QStringLiteral("whoosh");
        q.category = QStringLiteral("ui");
        QVERIFY(DafinSoundEffectsProvider::filter(page.items, q).items.size()
                < DafinSoundEffectsProvider::filter(page.items, all).items.size());
        q.pageSize = 10;
        q.category.clear();
        const SearchPage first = DafinSoundEffectsProvider::filter(page.items, q);
        QCOMPARE(first.items.size(), 10);
        QVERIFY(first.hasMore);
    }

    void catalogLookupPicksRenditions()
    {
        const QJsonValue v = json(kCatalogItem).object();
        QCOMPARE(CatalogProvider::lookup(v, QStringLiteral("files{width<=1920}.link")).toString(), QStringLiteral("hd"));
        QCOMPARE(CatalogProvider::lookup(v, QStringLiteral("files{width>=700}.link")).toString(), QStringLiteral("hd"));
        QCOMPARE(CatalogProvider::lookup(v, QStringLiteral("files.0.link")).toString(), QStringLiteral("4k"));
        QCOMPARE(CatalogProvider::lookup(v, QStringLiteral("user.name")).toString(), QStringLiteral("Ann"));
        QVERIFY(CatalogProvider::lookup(v, QStringLiteral("nope.x")).isNull());
    }

    void prettyTitles()
    {
        QCOMPARE(util::prettyTitle(QStringLiteral("https://www.pexels.com/video/city-at-night-99/")), QStringLiteral("City at night"));
        QCOMPARE(util::safeFileName(QStringLiteral("../../etc/passwd")), QStringLiteral("_etc_passwd"));
    }

    // ─── credentials & auth ──────────────────────────────────────────────────────────────────

    void fileSecretStoreRoundTrip()
    {
        QTemporaryDir dir;
        auto store = SecretStore::createFileStore(dir.path());
        QVERIFY(store->write(QStringLiteral("a"), QByteArray("s3cret\0bin", 10)));
        QCOMPARE(store->read(QStringLiteral("a")).value(), QByteArray("s3cret\0bin", 10));
        QVERIFY(!store->read(QStringLiteral("missing")).has_value());
        QVERIFY(store->remove(QStringLiteral("a")));
        QVERIFY(!store->read(QStringLiteral("a")).has_value());
#ifndef Q_OS_WIN
        const auto perms = QFile::permissions(dir.path() + QStringLiteral("/credentials.json"));
        QVERIFY(!(perms & (QFile::ReadGroup | QFile::ReadOther)));
#endif
    }

    void authConnectExpireLogoutRestore()
    {
        QTemporaryDir dir;
        QNetworkAccessManager net;
        {
            AuthManager auth(SecretStore::createFileStore(dir.path()));
            ProviderRegistry registry(&net, &auth);
            auth.setRegistry(&registry);
            registry.add(std::make_unique<FakeProvider>(&registry, QStringLiteral("stock"), QList<AssetKind>{AssetKind::Video}, true));
            auth.restore();
            QCOMPARE(auth.state(QStringLiteral("stock")), ConnectionState::NotConnected);

            QSignalSpy finished(&auth, &AuthManager::authFinished);
            auth.connectProvider(QStringLiteral("stock"), {{QStringLiteral("apiKey"), QStringLiteral("wrong")}});
            QCOMPARE(finished.size(), 1);
            QCOMPARE(finished.last().at(1).toBool(), false);
            QVERIFY(auth.credentials(QStringLiteral("stock")).isEmpty()); // a rejected key is not kept
            QCOMPARE(auth.state(QStringLiteral("stock")), ConnectionState::NotConnected);

            auth.connectProvider(QStringLiteral("stock"), {{QStringLiteral("apiKey"), QStringLiteral("good")}});
            QCOMPARE(finished.last().at(1).toBool(), true);
            QCOMPARE(auth.state(QStringLiteral("stock")), ConnectionState::Connected);
            QCOMPARE(auth.storedFieldIds(QStringLiteral("stock")), QStringList{QStringLiteral("apiKey")});

            auth.markExpired(QStringLiteral("stock"), QStringLiteral("rejected"));
            QCOMPARE(auth.state(QStringLiteral("stock")), ConnectionState::Expired);
            auth.reconnect(QStringLiteral("stock"));
            QCOMPARE(auth.state(QStringLiteral("stock")), ConnectionState::Connected);
        }
        {
            // "Restart": a new manager over the same store restores the session silently.
            AuthManager auth(SecretStore::createFileStore(dir.path()));
            ProviderRegistry registry(&net, &auth);
            auth.setRegistry(&registry);
            registry.add(std::make_unique<FakeProvider>(&registry, QStringLiteral("stock"), QList<AssetKind>{AssetKind::Video}, true));
            auth.restore();
            QCOMPARE(auth.state(QStringLiteral("stock")), ConnectionState::Connected);
            auth.logout(QStringLiteral("stock"));
            QCOMPARE(auth.state(QStringLiteral("stock")), ConnectionState::NotConnected);
        }
        {
            AuthManager auth(SecretStore::createFileStore(dir.path()));
            QVERIFY(auth.credentials(QStringLiteral("stock")).isEmpty()); // logout removed it from disk
        }
    }

    void legacyKeysMoveToSecureStore()
    {
        QTemporaryDir dir;
        QSettings().setValue(QStringLiteral("FreeLibrary/keys/pixabay-video"), QStringLiteral("k1"));
        QSettings().setValue(QStringLiteral("FreeLibrary/keys/custom"), QStringLiteral("k2"));
        QSettings().setValue(QStringLiteral("FreeLibrary/keys/pexels-video"), QStringLiteral("k3"));
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        auth.storeCredentials(QStringLiteral("pexels"), {{QStringLiteral("apiKey"), QStringLiteral("old")}});
        auth.migrateLegacyKeys();
        QCOMPARE(auth.credentials(QStringLiteral("pixabay")).value(QStringLiteral("apiKey")).toString(), QStringLiteral("k1"));
        QCOMPARE(auth.credentials(QStringLiteral("catalog-custom")).value(QStringLiteral("apiKey")).toString(), QStringLiteral("k2"));
        QVERIFY(!QSettings().contains(QStringLiteral("FreeLibrary/keys/pixabay-video")));
        // Pexels is retired: its old key is dropped, never moved, and a stored one is forgotten.
        QVERIFY(!QSettings().contains(QStringLiteral("FreeLibrary/keys/pexels-video")));
        QVERIFY(auth.credentials(QStringLiteral("catalog-pexels-video")).isEmpty());
        QVERIFY(auth.credentials(QStringLiteral("pexels")).isEmpty());
    }

    // ─── search model ────────────────────────────────────────────────────────────────────────

    void modelInterleavesPagesAndListsLockedProviders()
    {
        QTemporaryDir dir;
        QNetworkAccessManager net;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        auth.setRegistry(&registry);
        auto a = std::make_unique<FakeProvider>(&registry, QStringLiteral("a"), QList<AssetKind>{AssetKind::Video});
        auto b = std::make_unique<FakeProvider>(&registry, QStringLiteral("b"), QList<AssetKind>{AssetKind::Video});
        a->total = 3;
        b->total = 10;
        FakeProvider *bp = b.get();
        registry.add(std::move(a));
        registry.add(std::move(b));
        registry.add(std::make_unique<FakeProvider>(&registry, QStringLiteral("locked"), QList<AssetKind>{AssetKind::Video}, true));
        auth.restore();
        AssetSearchService service(&registry, &auth);
        AssetSearchModel::setService(&service);

        AssetSearchModel model;
        model.setKinds({QStringLiteral("video")});
        model.setPageSize(6);
        model.refresh();
        QCOMPARE(model.rowCount(), 9); // a: 3, b: 6
        QCOMPARE(model.get(0).value(QStringLiteral("providerId")).toString(), QStringLiteral("a"));
        QCOMPARE(model.get(1).value(QStringLiteral("providerId")).toString(), QStringLiteral("b"));
        const QVariantList problems = model.problems();
        QCOMPARE(problems.size(), 1);
        QCOMPARE(problems.first().toMap().value(QStringLiteral("code")).toString(), QStringLiteral("authRequired"));

        QVERIFY(model.canFetchMore({}));
        model.fetchMore({});
        QCOMPARE(model.rowCount(), 13); // b's remaining 4
        QVERIFY(!model.canFetchMore({}));

        // One provider only: page 1 was fetched above, so it comes from the response cache.
        const int before = bp->calls;
        model.setProviderId(QStringLiteral("b"));
        model.refresh();
        QCOMPARE(model.rowCount(), 6);
        QCOMPARE(bp->calls, before);
        model.setQuery(QStringLiteral("new words"));
        model.refresh();
        QCOMPARE(bp->calls, before + 1);
        AssetSearchModel::setService(nullptr);
    }

    // Reported: the NASA tab showed Europeana's results (and Iconify GIPHY's) until it was clicked
    // again. The grid asks for more as soon as the model is reset, and the old source still answered.
    void switchingSourceNeverShowsTheOldOne()
    {
        QTemporaryDir dir;
        QNetworkAccessManager net;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        auth.setRegistry(&registry);
        for (const QString &id : {QStringLiteral("europeana"), QStringLiteral("nasa")}) {
            auto p = std::make_unique<FakeProvider>(&registry, id, QList<AssetKind>{AssetKind::Video});
            p->total = 40;
            registry.add(std::move(p));
        }
        auth.restore();
        AssetSearchService service(&registry, &auth);
        AssetSearchModel::setService(&service);

        AssetSearchModel model;
        // What OnlineAssetBrowser's grid does when the list gets shorter than the view.
        connect(&model, &QAbstractItemModel::modelReset, &model, [&model] { model.loadMore(); });
        model.setKinds({QStringLiteral("video")});
        model.setPageSize(6);
        const auto only = [&model](const QString &id) {
            for (int row = 0; row < model.rowCount(); ++row) {
                if (model.get(row).value(QStringLiteral("providerId")).toString() != id)
                    return false;
            }
            return model.rowCount() == 6;
        };
        for (const QString &id : {QStringLiteral("europeana"), QStringLiteral("nasa"), QStringLiteral("europeana")}) {
            model.setProviderId(id);
            model.refresh();
            QVERIFY2(only(id), qPrintable(QStringLiteral("%1: %2 rows").arg(id).arg(model.rowCount())));
        }
        // A click does not wait for the typing pause, and asking for more meanwhile adds nothing old.
        model.setProviderId(QStringLiteral("nasa"));
        model.loadMore();
        QVERIFY(only(QStringLiteral("europeana")));
        QCoreApplication::processEvents();
        QTRY_VERIFY_WITH_TIMEOUT(only(QStringLiteral("nasa")), 200);
        AssetSearchModel::setService(nullptr);
    }

    void rateLimitedProviderIsSkippedUntilRetryAfter()
    {
        QTemporaryDir dir;
        QNetworkAccessManager net;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        auth.setRegistry(&registry);
        auto p = std::make_unique<FakeProvider>(&registry, QStringLiteral("busy"), QList<AssetKind>{AssetKind::Video});
        FakeProvider *fp = p.get();
        registry.add(std::move(p));
        AssetSearchService service(&registry, &auth);

        fp->nextError = ProviderError::make(ProviderError::Code::RateLimited, QStringLiteral("slow down"), 429, 120);
        ProviderError seen;
        SearchRequest r;
        r.query = QStringLiteral("x");
        service.search(QStringLiteral("busy"), r, [&](const SearchPage &, const ProviderError &e) { seen = e; });
        QCOMPARE(seen.code, ProviderError::Code::RateLimited);
        QVERIFY(service.blockedSeconds(QStringLiteral("busy")) >= 100);
        const int calls = fp->calls;
        r.query = QStringLiteral("y");
        service.search(QStringLiteral("busy"), r, [&](const SearchPage &, const ProviderError &e) { seen = e; });
        QCOMPARE(seen.code, ProviderError::Code::RateLimited);
        QCOMPARE(fp->calls, calls); // not asked again while blocked
    }

    // A tab's grid (its model) goes away when another tab opens, often while a provider is still
    // waiting on the network. Its searches are cancelled then, so the late answer is dropped instead
    // of landing in a deleted model (the Windows crash of 2026-11-10, build 32).
    void modelCancelsItsSearchesWhenDestroyed()
    {
        QTemporaryDir dir;
        QNetworkAccessManager net;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        auth.setRegistry(&registry);
        auto p = std::make_unique<SlowProvider>(&registry);
        SlowProvider *slow = p.get();
        registry.add(std::move(p));
        auth.restore();
        AssetSearchService service(&registry, &auth);
        AssetSearchModel::setService(&service);

        auto model = std::make_unique<AssetSearchModel>();
        model->setKinds({QStringLiteral("sticker")});
        model->refresh();
        QVERIFY(model->loading());
        QCOMPARE(slow->waiting.size(), qsizetype(1));

        model.reset();
        QVERIFY(*slow->waiting.first().cancelled);
        slow->answerAll(); // what every provider does with a cancelled request: nothing
        AssetSearchModel::setService(nullptr);
    }

    // The same with the real Dafin library, whose index comes from the network: the tab closes
    // before the index arrives.
    void libraryIndexArrivingAfterTheTabClosed()
    {
        QTemporaryDir dir;
        const QString indexPath = dir.path() + QStringLiteral("/index.json");
        {
            QFile f(indexPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(kDafinIndex);
        }
        QNetworkAccessManager net;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        auth.setRegistry(&registry);
        auto p = std::make_unique<DafinLibraryProvider>(&registry, QUrl::fromLocalFile(indexPath));
        DafinLibraryProvider *library = p.get();
        registry.add(std::move(p));
        auth.restore();
        AssetSearchService service(&registry, &auth);
        AssetSearchModel::setService(&service);

        auto model = std::make_unique<AssetSearchModel>();
        model->setKinds({QStringLiteral("sticker")});
        model->refresh();
        QVERIFY(model->loading());
        model.reset();

        // Once the index is in, the library answers at once; by then the late answer for the
        // closed tab has been delivered (and dropped).
        bool answered = false;
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
                                     SearchRequest r;
                                     r.kind = AssetKind::Sticker;
                                     answered = false;
                                     library->search(r, [&](const SearchPage &, const ProviderError &) { answered = true; });
                                     return answered;
                                 }()),
                                 5000);
        AssetSearchModel::setService(nullptr);
    }

    // ─── downloads & database ────────────────────────────────────────────────────────────────

    void downloadRecordsImportsAndReuses()
    {
        QTemporaryDir dir;
        QTemporaryDir src;
        const QString lottiePath = src.path() + QStringLiteral("/heart.json");
        {
            QFile f(lottiePath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(kMiniLottie);
        }
        QNetworkAccessManager net;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        auth.setRegistry(&registry);
        auto p = std::make_unique<FakeProvider>(&registry, QStringLiteral("lib"), QList<AssetKind>{AssetKind::Sticker});
        registry.add(std::move(p));
        LocalAssetDatabase db(dir.path() + QStringLiteral("/assets.json"));
        DownloadManager downloads(&net, &registry, &db);
        QStringList imported;
        downloads.setImporter([&](const QStringList &paths) { imported << paths; return QStringList{QStringLiteral("bin-1")}; });

        AssetItem item;
        item.providerId = QStringLiteral("lib");
        item.id = QStringLiteral("heart");
        item.kind = AssetKind::Sticker;
        item.title = QStringLiteral("Heart");
        item.license = QStringLiteral("CC0 1.0");
        item.downloadUrl = QUrl::fromLocalFile(lottiePath);

        QSignalSpy done(&downloads, &DownloadManager::downloaded);
        downloads.enqueue(item);
        QVERIFY(done.wait(5000));
        QCOMPARE(done.first().at(1).toString(), QStringLiteral("bin-1"));
        const QString saved = done.first().at(2).toString();
        QVERIFY(session::isSessionFile(saved));
        QCOMPARE(downloads.state(item.key()), DownloadManager::State::Done);
        const auto record = db.find(item.key());
        QVERIFY(record.has_value());
        QCOMPARE(record->license, QStringLiteral("CC0 1.0"));
        QCOMPARE(record->storage, QStringLiteral("session"));

        // Again: no new transfer, just a fresh import.
        downloads.enqueue(item);
        QCOMPARE(done.size(), 2);
        QCOMPARE(imported.size(), 2);

        // Persisted, then reconciled away once the file is gone.
        db.flush();
        LocalAssetDatabase reread(dir.path() + QStringLiteral("/assets.json"));
        reread.load();
        QVERIFY(reread.find(item.key()).has_value());
        QFile::remove(saved);
        QCOMPARE(reread.reconcile(), 1);
        QVERIFY(!reread.find(item.key()).has_value());

        // Dafin: still known by its path (also after a restart), so it can be fetched again to
        // exactly there, without a second Media row.
        reread.flush();
        LocalAssetDatabase later(dir.path() + QStringLiteral("/assets.json"));
        later.load();
        QVERIFY(later.findByPath(saved).has_value());
        DownloadManager again(&net, &registry, &later);
        again.setImporter([&](const QStringList &paths) { imported << paths; return QStringList{QStringLiteral("bin-2")}; });
        QVERIFY(again.canRestore(saved));
        QVERIFY(!again.canRestore(dir.path() + QStringLiteral("/never-downloaded.mp4")));
        QSignalSpy restored(&again, &DownloadManager::restored);
        again.restore(saved);
        QVERIFY(restored.wait(5000));
        QCOMPARE(restored.first().at(0).toString(), saved);
        QVERIFY(QFileInfo::exists(saved));
        QCOMPARE(imported.size(), 2);
        QCOMPARE(again.localPath(item.key()), saved);
        QVERIFY(!again.canRestore(saved));
    }

    // Dafin: the one "downloaded" state the tabs read. Ready while the file is on disk and in
    // Media; removed from Media → "download" again (remembered across a restart); downloading
    // again re-imports the same file instead of fetching a second copy.
    void downloadedStateFollowsMedia()
    {
        QTemporaryDir dir;
        QTemporaryDir src;
        const QString lottiePath = src.path() + QStringLiteral("/star.json");
        {
            QFile f(lottiePath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(kMiniLottie);
        }
        QNetworkAccessManager net;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        auth.setRegistry(&registry);
        registry.add(std::make_unique<FakeProvider>(&registry, QStringLiteral("lib"), QList<AssetKind>{AssetKind::Sticker}));
        const QString dbPath = dir.path() + QStringLiteral("/assets.json");
        LocalAssetDatabase db(dbPath);
        DownloadManager downloads(&net, &registry, &db);
        QStringList imported;
        downloads.setImporter([&](const QStringList &paths) { imported << paths; return QStringList{QStringLiteral("bin-1")}; });

        AssetItem item;
        item.providerId = QStringLiteral("lib");
        item.id = QStringLiteral("star");
        item.kind = AssetKind::Sticker;
        item.downloadUrl = QUrl::fromLocalFile(lottiePath);

        QCOMPARE(downloads.localPath(item.key()), QString());
        QSignalSpy done(&downloads, &DownloadManager::downloaded);
        downloads.enqueue(item);
        QVERIFY(done.wait(5000));
        const QString saved = done.first().at(2).toString();
        QCOMPARE(downloads.localPath(item.key()), saved);
        // The Lottie preview now draws (and the card drags) the downloaded file.
        QCOMPARE(downloads.previewPath(item.key()), saved);

        // Removed from Media: back to "download", the file stays.
        QCOMPARE(db.setRemovedFromMedia(saved, false).size(), 0);
        QCOMPARE(db.setRemovedFromMedia(saved, true), QStringList{item.key()});
        QCOMPARE(downloads.state(item.key()), DownloadManager::State::None);
        QCOMPARE(downloads.localPath(item.key()), QString());
        QVERIFY(QFileInfo::exists(saved));

        // Remembered across a restart.
        db.flush();
        {
            LocalAssetDatabase reread(dbPath);
            reread.load();
            QCOMPARE(reread.reconcile(), 0);
            QVERIFY(reread.find(item.key())->removedFromMedia);
        }

        // Download again: the same file is imported, nothing new is written.
        const QStringList filesBefore = QDir(QFileInfo(saved).absolutePath()).entryList(QDir::Files);
        downloads.enqueue(item);
        QCOMPARE(done.size(), 2);
        QCOMPARE(done.last().at(2).toString(), saved);
        QCOMPARE(imported.last(), saved);
        QCOMPARE(QDir(QFileInfo(saved).absolutePath()).entryList(QDir::Files), filesBefore);
        QCOMPARE(downloads.localPath(item.key()), saved);

        // Back in Media some other way (undo, imported again): ready again.
        QCOMPARE(db.setRemovedFromMedia(saved, true).size(), 1);
        QCOMPARE(db.setRemovedFromMedia(saved, false).size(), 1);
        QCOMPARE(downloads.state(item.key()), DownloadManager::State::Done);
    }

    void stickerThatIsNotLottieIsRejected()
    {
        QTemporaryDir dir;
        QTemporaryDir src;
        const QString path = src.path() + QStringLiteral("/page.json");
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(kNotLottie);
        }
        QNetworkAccessManager net;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        auth.setRegistry(&registry);
        registry.add(std::make_unique<FakeProvider>(&registry, QStringLiteral("lib"), QList<AssetKind>{AssetKind::Sticker}));
        LocalAssetDatabase db(dir.path() + QStringLiteral("/assets.json"));
        DownloadManager downloads(&net, &registry, &db);
        AssetItem item;
        item.providerId = QStringLiteral("lib");
        item.id = QStringLiteral("page");
        item.kind = AssetKind::Sticker;
        item.downloadUrl = QUrl::fromLocalFile(path);
        QSignalSpy failed(&downloads, &DownloadManager::failed);
        downloads.enqueue(item);
        QVERIFY(failed.wait(5000));
        QCOMPARE(downloads.state(item.key()), DownloadManager::State::Failed);
        QVERIFY(!db.find(item.key()).has_value());
    }

    void databaseIgnoresNewerSchema()
    {
        QTemporaryDir dir;
        const QString path = dir.path() + QStringLiteral("/assets.json");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(kNewerSchema);
        f.close();
        LocalAssetDatabase db(path);
        db.load();
        QVERIFY(db.all().isEmpty());
    }

    // ─── Dafin: sources added with the Pexels removal ────────────────────────────────────────

    void coverrPicksTheDownloadAndPages()
    {
        const SearchPage p = CoverrProvider::parse(json(kCoverrPage), 1, 2);
        QCOMPARE(p.items.size(), 1); // the hit without a file is left out
        const AssetItem &a = p.items.first();
        QCOMPARE(a.key(), QStringLiteral("coverr:abc"));
        QCOMPARE(a.downloadUrl.toString(), QStringLiteral("https://c/dl.mp4"));
        QCOMPARE(a.previewUrl.toString(), QStringLiteral("https://c/prev.mp4"));
        QCOMPARE(a.durationSeconds, 12.5);
        QCOMPARE(a.height, 1080);
        QVERIFY(p.hasMore);                                         // page 1 of 3
        QVERIFY(!CoverrProvider::parse(json(kCoverrPage), 3, 2).hasMore); // the last one
    }

    void wikimediaRanksKindsAndCredits()
    {
        const SearchPage p = WikimediaCommonsProvider::parse(json(kWikimediaPage), AssetKind::Video);
        QCOMPARE(p.items.size(), 2); // the photo is not a video
        QCOMPARE(p.items.at(0).title, QStringLiteral("First clip")); // search rank, not answer order
        const AssetItem &b = p.items.at(1);
        QCOMPARE(b.author, QStringLiteral("Ana & Bo"));
        QCOMPARE(b.license, QStringLiteral("CC BY-SA 4.0"));
        QCOMPARE(b.durationSeconds, 31.2);
        QCOMPARE(b.previewUrl.toString(),
                 QStringLiteral("https://upload.wikimedia.org/wikipedia/commons/transcoded/b/bc/Second_clip.webm/Second_clip.webm.480p.vp9.webm"));
        QVERIFY(p.hasMore);
        const SearchPage photos = WikimediaCommonsProvider::parse(json(kWikimediaPage), AssetKind::Image);
        QCOMPARE(photos.items.size(), 1);
        QCOMPARE(photos.items.first().kind, AssetKind::Image);
    }

    void internetArchivePicksFilesAndLicences()
    {
        const SearchPage p = InternetArchiveProvider::parse(json(kArchiveSearch), AssetKind::Video, 1, 2);
        QCOMPARE(p.items.size(), 2);
        QCOMPARE(p.items.first().author, QStringLiteral("Studio A, Studio B"));
        QCOMPARE(p.items.first().license, QStringLiteral("Public domain"));
        QCOMPARE(p.items.at(1).license, QStringLiteral("CC BY-NC 3.0"));
        QCOMPARE(p.items.first().thumbnailUrl.toString(), QStringLiteral("https://archive.org/services/img/old_film_1"));
        QVERIFY(p.hasMore); // 2 of 3
        QCOMPARE(InternetArchiveProvider::pickFile(json(kArchiveMetadata), AssetKind::Video), QStringLiteral("film.mp4"));
        QCOMPARE(InternetArchiveProvider::pickFile(json(kArchiveMetadata), AssetKind::Image), QStringLiteral("poster_orig.png"));
        QCOMPARE(InternetArchiveProvider::licenseName(QStringLiteral("https://creativecommons.org/publicdomain/zero/1.0/")),
                 QStringLiteral("CC0 1.0"));
    }

    void nasaSplitsKindsAndPicksTheOriginal()
    {
        const SearchPage videos = NasaProvider::parse(json(kNasaSearch), AssetKind::Video);
        QCOMPARE(videos.items.size(), 1);
        const AssetItem &v = videos.items.first();
        QCOMPARE(v.key(), QStringLiteral("nasa:Launch_1"));
        QCOMPARE(v.thumbnailUrl.toString(), QStringLiteral("https://n/launch.jpg"));
        QCOMPARE(v.previewUrl.toString(), QStringLiteral("https://images-assets.nasa.gov/video/Launch_1/Launch_1~mobile.mp4"));
        QVERIFY(videos.hasMore);
        QCOMPARE(NasaProvider::parse(json(kNasaSearch), AssetKind::Image).items.first().id, QStringLiteral("PIA1"));
        QCOMPARE(NasaProvider::pickFile(json(kNasaAssets), AssetKind::Video).toString(),
                 QStringLiteral("https://images-assets.nasa.gov/video/Launch_1/Launch_1~orig.mp4"));
    }

    void stickerSourcesArePicturesWithLicences()
    {
        const SearchPage icons = IconifyProvider::parse(json(kIconifySearch), 0, 32);
        QCOMPARE(icons.items.size(), 2); // "bad" has no prefix
        const AssetItem &i = icons.items.first();
        QCOMPARE(i.license, QStringLiteral("Apache 2.0"));
        QCOMPARE(i.extra.value(QStringLiteral("format")).toString(), QStringLiteral("svg"));
        QVERIFY(i.downloadUrl.toString().startsWith(QStringLiteral("https://api.iconify.design/mdi/arrow-left.svg")));

        const SearchPage gifs = GiphyProvider::parse(json(kGiphyPage), 0, 1);
        QCOMPARE(gifs.items.size(), 1);
        QCOMPARE(gifs.items.first().thumbnailUrl.toString(), QStringLiteral("https://media.giphy.com/media/g1/200_s.gif"));
        QCOMPARE(gifs.items.first().width, 480);
        QVERIFY(gifs.hasMore); // 1 of 3

        const SearchPage avatars = DiceBearProvider::makePage(QStringLiteral("Ana Maria"), 1);
        QCOMPARE(avatars.items.size(), DiceBearProvider::styles().size());
        QSet<QString> keys;
        for (const AssetItem &a : avatars.items)
            keys.insert(a.key());
        QCOMPARE(keys.size(), avatars.items.size());
        QVERIFY(avatars.items.first().downloadUrl.toEncoded().contains("seed=Ana%20Maria"));
        QVERIFY(DiceBearProvider::makePage(QStringLiteral("Ana Maria"), 2).items.first().key() != avatars.items.first().key());

        // A picture sticker is saved under its own extension (DiceBear links end in "/svg").
        QNetworkAccessManager net;
        QTemporaryDir dir;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        DiceBearProvider dice(&registry);
        DownloadSpec spec;
        dice.download(avatars.items.first(), [&spec](const DownloadSpec &s, const ProviderError &) { spec = s; });
        QVERIFY(spec.suggestedFileName.endsWith(QStringLiteral(".svg")));
    }

    void flaticonListsFreeIconsAndReadsTheSignedLink()
    {
        const SearchPage page = FlaticonProvider::parse(json(kFlaticonPage), 3);
        QCOMPARE(page.items.size(), 1); // the premium icon and the one with no picture are left out
        const AssetItem &home = page.items.first();
        QCOMPARE(home.key(), QStringLiteral("flaticon:25694"));
        QCOMPARE(home.kind, AssetKind::Sticker);
        QCOMPARE(home.title, QStringLiteral("Home"));
        QCOMPARE(home.author, QStringLiteral("Freepik"));
        QCOMPARE(home.thumbnailUrl.toString(), QStringLiteral("https://cdn/128.png"));
        QCOMPARE(home.pageUrl.toString(), QStringLiteral("https://www.flaticon.com/free-icon/home_25694"));
        QCOMPARE(home.authorUrl.toString(), QStringLiteral("https://www.flaticon.com/authors/freepik"));
        QCOMPARE(home.extra.value(QStringLiteral("format")).toString(), QStringLiteral("svg"));
        QVERIFY(home.downloadUrl.isEmpty()); // resolved at download, the paid call
        QVERIFY(home.attribution.contains(QStringLiteral("Flaticon")));
        QVERIFY(page.hasMore); // page 1 of 4
        QCOMPARE(page.totalResults, 12);

        QString name;
        QCOMPARE(FlaticonProvider::downloadLink(json(kFlaticonDownload), &name).toString(),
                 QStringLiteral("https://downloadscdn/home.svg?token=t"));
        QCOMPARE(name, QStringLiteral("home.svg"));
        QVERIFY(FlaticonProvider::downloadLink(json(R"({"data":{}})")).isEmpty());
        QVERIFY(FlaticonProvider::isPremiumRefusal(
            403, R"({"message":"The user cannot download this item because it is premium"})"));
        QVERIFY(!FlaticonProvider::isPremiumRefusal(403, R"({"message":"Invalid API key"})"));
        QVERIFY(!FlaticonProvider::isPremiumRefusal(401, "premium"));

        // No key: nothing is sent, and the section says where to add one.
        QNetworkAccessManager net;
        QTemporaryDir dir;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        FlaticonProvider flaticon(&registry);
        QVERIFY(flaticon.info().requiresAccount);
        QVERIFY(flaticon.info().ownSection);
        ProviderError searchError;
        flaticon.search(SearchRequest{}, [&searchError](const SearchPage &, const ProviderError &e) { searchError = e; });
        QCOMPARE(searchError.code, ProviderError::Code::AuthRequired);
        ProviderError downloadError;
        flaticon.download(home, [&downloadError](const DownloadSpec &, const ProviderError &e) { downloadError = e; });
        QCOMPARE(downloadError.code, ProviderError::Code::AuthRequired);
    }

    void lordiconListsFreeLottiesAndKnowsWhenLinksExpire()
    {
        const SearchPage page = LordiconProvider::parse(json(kLordiconPage), 3);
        QCOMPARE(page.items.size(), 1); // the premium icon and the one with no JSON are left out
        QVERIFY(page.hasMore);          // a full page (three rows came back for three asked)
        const AssetItem &man = page.items.first();
        QCOMPARE(man.key(), QStringLiteral("lordicon:wired-outline-3"));
        QCOMPARE(man.title, QStringLiteral("Avatar Man"));
        QCOMPARE(man.thumbnailUrl.toString(), QStringLiteral("https://api.lordicon.com/p3.svg"));
        QCOMPARE(man.previewUrl, man.downloadUrl); // the Lottie itself, drawn by Dafin
        QCOMPARE(man.extra.value(QStringLiteral("format")).toString(), QStringLiteral("lottie"));
        QCOMPARE(man.extra.value(QStringLiteral("index")).toInt(), 3);
        QVERIFY(man.attribution.contains(QStringLiteral("Lordicon")));
        QVERIFY(LordiconProvider::attributionLink().toString().contains(QStringLiteral("utm_source=dafin")));
        QVERIFY(!LordiconProvider::parse(json(kLordiconPage), 10).hasMore);

        QCOMPARE(LordiconProvider::linkExpiry(QUrl(QString::fromLatin1(kLordiconLateLink))), qint64(4102444800));
        QCOMPARE(LordiconProvider::linkExpiry(QUrl(QString::fromLatin1(kLordiconOldLink))), qint64(1000));
        QCOMPARE(LordiconProvider::linkExpiry(QUrl(QStringLiteral("https://api.lordicon.com/p3.svg"))), qint64(0));

        // download() also reports the use to Lordicon; a dead local proxy keeps that from leaving the machine.
        QNetworkAccessManager net;
        net.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), 9));
        QTemporaryDir dir;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        LordiconProvider lordicon(&registry);
        QVERIFY(lordicon.info().requiresAccount);
        ProviderError searchError;
        lordicon.search(SearchRequest{}, [&searchError](const SearchPage &, const ProviderError &e) { searchError = e; });
        QCOMPARE(searchError.code, ProviderError::Code::AuthRequired);

        // With a token and a link that is still good, the download is the link itself, saved as .json,
        // with the token sent only to Lordicon's host.
        registry.updateCredentials(QStringLiteral("lordicon"), {{QStringLiteral("apiToken"), QStringLiteral("t0k")}});
        DownloadSpec spec;
        ProviderError downloadError;
        lordicon.download(man, [&](const DownloadSpec &s, const ProviderError &e) { spec = s; downloadError = e; });
        QVERIFY(downloadError.ok());
        QCOMPARE(spec.request.url(), man.downloadUrl);
        QVERIFY(spec.suggestedFileName.endsWith(QStringLiteral("[wired-outline-3].json")));
        QCOMPARE(spec.request.rawHeader("Authorization"), QByteArray("Bearer t0k"));
    }

    void modelSourcesReadGlbAndCursors()
    {
        QString next;
        const SearchPage s = SketchfabProvider::parse(json(kSketchfabSearch), &next);
        QCOMPARE(s.items.size(), 2);
        QCOMPARE(next, QStringLiteral("24"));
        QVERIFY(s.hasMore);
        const AssetItem &car = s.items.first();
        QCOMPARE(car.kind, AssetKind::Model3d);
        QCOMPARE(car.thumbnailUrl.toString(), QStringLiteral("https://s/448.jpg"));
        QCOMPARE(car.license, QStringLiteral("CC Attribution"));
        QCOMPARE(s.items.at(1).license, QStringLiteral("CC BY-NC 4.0")); // a slug becomes a name
        QCOMPARE(SketchfabProvider::glbUrl(json(kSketchfabDownload)).toString(), QStringLiteral("https://s3/model.glb"));

        // Two results came back for a page of two, so there may be another page; the one with no
        // file is left out.
        const SearchPage p = PolyPizzaProvider::parse(json(kPolyPizzaPage), 2);
        QCOMPARE(p.items.size(), 1);
        QVERIFY(p.hasMore);
        QCOMPARE(p.totalResults, 2);
        QCOMPARE(p.items.first().author, QStringLiteral("Quaternius"));
        QCOMPARE(p.items.first().extra.value(QStringLiteral("faces")).toLongLong(), 500LL);
        QCOMPARE(util::fileExtensionFor(p.items.first().downloadUrl, AssetKind::Model3d), QStringLiteral("glb"));
        // A short page is the last one.
        QVERIFY(!PolyPizzaProvider::parse(json(kPolyPizzaPage), 32).hasMore);

        CursorBook book;
        bool known = false;
        book.cursorFor(QStringLiteral("car"), 2, &known);
        QVERIFY(!known); // page 2 before page 1 answered
        book.remember(QStringLiteral("car"), 2, QStringLiteral("24"));
        QCOMPARE(book.cursorFor(QStringLiteral("car"), 2, &known), QStringLiteral("24"));
        QVERIFY(known);
    }

    // Poly Pizza's v1.1 API has no /popular, ignores lowercase parameters and counts pages from 0.
    // This pins the address so none of that comes back.
    void polyPizzaAsksForTheV11Address()
    {
        SearchRequest typed;
        typed.kind = AssetKind::Model3d;
        typed.query = QStringLiteral(" tree/house ");
        typed.pageSize = 24;
        const QUrl first = PolyPizzaProvider::searchUrl(typed);
        QCOMPARE(first.host(), QStringLiteral("api.poly.pizza"));
        QCOMPARE(first.path(), QStringLiteral("/v1.1/search/tree house"));
        QCOMPARE(QUrlQuery(first).queryItemValue(QStringLiteral("Limit")), QStringLiteral("24"));
        QVERIFY(!QUrlQuery(first).hasQueryItem(QStringLiteral("Page"))); // page 1 is the default
        QVERIFY(!QUrlQuery(first).hasQueryItem(QStringLiteral("License")));
        QVERIFY(!first.query().contains(QStringLiteral("limit"))); // lowercase is silently ignored

        typed.page = 3;
        QCOMPARE(QUrlQuery(PolyPizzaProvider::searchUrl(typed)).queryItemValue(QStringLiteral("Page")),
                 QStringLiteral("2"));

        typed.pageSize = 500; // the API's cap is 32
        QCOMPARE(QUrlQuery(PolyPizzaProvider::searchUrl(typed)).queryItemValue(QStringLiteral("Limit")),
                 QStringLiteral("32"));

        // Nothing typed: no /popular. A bare /search is a 400, so it browses CC0 models.
        SearchRequest browse;
        browse.kind = AssetKind::Model3d;
        const QUrl browseUrl = PolyPizzaProvider::searchUrl(browse);
        QCOMPARE(browseUrl.path(), QStringLiteral("/v1.1/search"));
        QCOMPARE(QUrlQuery(browseUrl).queryItemValue(QStringLiteral("License")), QStringLiteral("1"));
        QVERIFY(!browseUrl.path().contains(QStringLiteral("popular")));
    }

    void filtersAndOwnSections()
    {
        int lo = -1, hi = -1;
        QVERIFY(lengthRange(QStringLiteral("medium"), &lo, &hi));
        QCOMPARE(lo, 60);
        QCOMPARE(hi, 180);
        QVERIFY(lengthRange(QStringLiteral("extended"), &lo, &hi));
        QCOMPARE(hi, 0);
        QVERIFY(!lengthRange(QStringLiteral("nope"), &lo, &hi));
        QStringList ids;
        for (const QVariant &f : searchFilters(AssetKind::Music))
            ids.append(f.toMap().value(QStringLiteral("id")).toString());
        QCOMPARE(ids, (QStringList{QStringLiteral("genre"), QStringLiteral("mood"), QStringLiteral("length"), QStringLiteral("commercial")}));
        QCOMPARE(kindFromString(QStringLiteral("model3d")), AssetKind::Model3d);
        QCOMPARE(kindToString(AssetKind::Image), QStringLiteral("image"));

        QTemporaryDir dir;
        QNetworkAccessManager net;
        AuthManager auth(SecretStore::createFileStore(dir.path()));
        ProviderRegistry registry(&net, &auth);
        auth.setRegistry(&registry);
        auto pool = std::make_unique<FakeProvider>(&registry, QStringLiteral("pool"), QList<AssetKind>{AssetKind::Music});
        auto archive = std::make_unique<FakeProvider>(&registry, QStringLiteral("archive"), QList<AssetKind>{AssetKind::Music});
        auto plain = std::make_unique<FakeProvider>(&registry, QStringLiteral("plain"), QList<AssetKind>{AssetKind::Music});
        pool->filterIds = {QStringLiteral("genre")};
        archive->ownSection = true;
        archive->filterIds = {QStringLiteral("genre")};
        FakeProvider *poolp = pool.get();
        FakeProvider *archivep = archive.get();
        FakeProvider *plainp = plain.get();
        registry.add(std::move(pool));
        registry.add(std::move(archive));
        registry.add(std::move(plain));
        auth.restore();
        AssetSearchService service(&registry, &auth);
        AssetSearchModel::setService(&service);

        AssetSearchModel model;
        model.setKinds({QStringLiteral("music")});
        model.setPageSize(5);
        model.refresh();
        QCOMPARE(model.rowCount(), 10); // pool + plain; the own-section archive stays out of "All"
        QCOMPARE(archivep->calls, 0);
        QVERIFY(!model.sources().isEmpty());

        // A filter: only sources that can apply it answer, and they receive it.
        model.setFilters({{QStringLiteral("genre"), QStringLiteral("jazz")}, {QStringLiteral("mood"), QString()}});
        model.refresh();
        QCOMPARE(model.rowCount(), 5);
        QCOMPARE(poolp->lastFilters, (QVariantMap{{QStringLiteral("genre"), QStringLiteral("jazz")}})); // empties dropped
        QCOMPARE(plainp->calls, 1); // only the unfiltered round asked it
        model.setFilters({});
        model.refresh();
        QCOMPARE(model.rowCount(), 10);

        // Picked by name, the own-section source answers.
        model.setProviderId(QStringLiteral("archive"));
        model.refresh();
        QCOMPARE(model.rowCount(), 5);
        QCOMPARE(archivep->calls, 1);
        AssetSearchModel::setService(nullptr);
    }

    void cleanupTestCase()
    {
        session::remove();
    }
};

QTEST_MAIN(TstOnlineAssets)
#include "tst_onlineassets.moc"
