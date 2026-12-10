// Dafin: the museum / archive providers and Poly Haven parse stored answers. Shapes follow each
// service's published documentation; none of this touches the network.
#include "app/online/library/providers/PolyHavenProvider.h"
#include "app/online/library/providers/PublicDomainProviders.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

#include "tst_publicdomain_fixtures.h"

using namespace dafin::assets;

namespace {
QJsonDocument doc(const char *json)
{
    return QJsonDocument::fromJson(QByteArray(json));
}
} // namespace

class TstPublicDomain : public QObject
{
    Q_OBJECT
private slots:
    void metKeepsOnlyPublicDomainWithPicture()
    {
        AssetItem a;
        QVERIFY(MetMuseumProvider::parseObject(doc(kJson0).object(), &a));
        QCOMPARE(a.key(), QStringLiteral("met-museum:436535"));
        QCOMPARE(a.kind, AssetKind::Image);
        QCOMPARE(a.downloadUrl.toString(), QStringLiteral("https://images.metmuseum.org/a.jpg"));
        QCOMPARE(a.thumbnailUrl.toString(), QStringLiteral("https://images.metmuseum.org/a-small.jpg"));
        QVERIFY(a.attribution.contains(QStringLiteral("van Gogh")));
        QVERIFY(!MetMuseumProvider::parseObject(doc(kJson1).object(), &a));
        QVERIFY(!MetMuseumProvider::parseObject(doc(kJson2).object(), &a));
    }

    void smithsonianTakesFirstCc0Picture()
    {
        const SearchPage page = SmithsonianProvider::parse(doc(kJson3), 0, 2);
        QCOMPARE(page.items.size(), 1);
        QCOMPARE(page.items.first().downloadUrl.toString(), QStringLiteral("https://ids.si.edu/ids/deliveryService?id=B"));
        QVERIFY(page.hasMore);
        QCOMPARE(page.totalResults, 120);
    }

    void locChecksRights()
    {
        QVERIFY(LibraryOfCongressProvider::rightsAreCleared(QStringLiteral("No known restrictions on publication.")));
        QVERIFY(!LibraryOfCongressProvider::rightsAreCleared(QStringLiteral("Rights status not evaluated. Contact the holder.")));
        const SearchPage page = LibraryOfCongressProvider::parse(doc(kJson4));
        QCOMPARE(page.items.size(), 2);
        QCOMPARE(page.items.at(0).id, QStringLiteral("2017645977"));
        QVERIFY(page.items.at(0).downloadable);
        QCOMPARE(page.items.at(0).downloadUrl.toString(), QStringLiteral("https://tile.loc.gov/l.jpg"));
        QVERIFY(!page.items.at(1).downloadable);
        QVERIFY(page.hasMore);
    }

    void europeanaOnlyOpenLicences()
    {
        QCOMPARE(EuropeanaProvider::licenseName(QStringLiteral("http://creativecommons.org/licenses/by/4.0/")), QStringLiteral("CC BY 4.0"));
        QCOMPARE(EuropeanaProvider::licenseName(QStringLiteral("http://creativecommons.org/licenses/by-sa/3.0/")), QStringLiteral("CC BY-SA 3.0"));
        QCOMPARE(EuropeanaProvider::licenseName(QStringLiteral("http://creativecommons.org/publicdomain/zero/1.0/")), QStringLiteral("CC0"));
        QVERIFY(EuropeanaProvider::licenseName(QStringLiteral("http://creativecommons.org/licenses/by-nc/4.0/")).isEmpty());
        QVERIFY(EuropeanaProvider::licenseName(QStringLiteral("http://creativecommons.org/licenses/by-nd/4.0/")).isEmpty());
        QVERIFY(EuropeanaProvider::licenseName(QStringLiteral("http://rightsstatements.org/vocab/InC/1.0/")).isEmpty());
        QVERIFY(!EuropeanaProvider::licenseName(QStringLiteral("http://creativecommons.org/publicdomain/mark/1.0/")).isEmpty());

        const char *json = kJson5;
        const SearchPage videos = EuropeanaProvider::parse(doc(json), AssetKind::Video, 1, 12);
        QCOMPARE(videos.items.size(), 2);
        QVERIFY(videos.items.at(0).downloadable);
        QVERIFY(!videos.items.at(1).downloadable); // a player page, not a file
        QVERIFY(videos.hasMore);
        QCOMPARE(EuropeanaProvider::parse(doc(json), AssetKind::Image, 1, 12).items.size(), 1);
    }

    void clevelandAndChicago()
    {
        const SearchPage c = ClevelandMuseumProvider::parse(doc(kJson6), 0, 5);
        QCOMPARE(c.items.size(), 1);
        QCOMPARE(c.items.first().downloadUrl.toString(), QStringLiteral("https://cma/print.jpg"));
        QVERIFY(c.hasMore);

        const SearchPage a = ArtInstituteChicagoProvider::parse(doc(kJson7));
        QCOMPARE(a.items.size(), 1);
        QCOMPARE(a.items.first().author, QStringLiteral("Georges Seurat"));
        QCOMPARE(a.items.first().downloadUrl.toString(), QStringLiteral("https://www.artic.edu/iiif/2/abc/full/1686,/0/default.jpg"));
        QVERIFY(a.hasMore);
    }

    void polyHavenListFiltersAndSorts()
    {
        const QJsonObject all = doc(kJson8).object();
        const SearchPage pictures = PolyHavenProvider::parseAssets(all, AssetKind::Image, QString(), QString(), 1, 10);
        QCOMPARE(pictures.items.size(), 2);
        QCOMPARE(pictures.items.at(0).id, QStringLiteral("terracotta_floor_tiles")); // most downloaded first
        QCOMPARE(PolyHavenProvider::parseAssets(all, AssetKind::Image, QStringLiteral("hdris"), QString(), 1, 10).items.size(), 1);
        QCOMPARE(PolyHavenProvider::parseAssets(all, AssetKind::Image, QString(), QStringLiteral("abbey"), 1, 10).items.size(), 1);
        const SearchPage models = PolyHavenProvider::parseAssets(all, AssetKind::Model3d, QString(), QString(), 1, 10);
        QCOMPARE(models.items.size(), 1);
        QCOMPARE(models.items.first().kind, AssetKind::Model3d);
        QCOMPARE(models.items.first().extra.value(QStringLiteral("type")).toInt(), 2);
        QVERIFY(models.items.first().thumbnailUrl.toString().contains(QStringLiteral("format=jpg")));
        const SearchPage paged = PolyHavenProvider::parseAssets(all, AssetKind::Image, QString(), QString(), 1, 1);
        QCOMPARE(paged.items.size(), 1);
        QVERIFY(paged.hasMore);
    }

    void polyHavenPicksFiles()
    {
        QCOMPARE(PolyHavenProvider::pickResolution({"1k", "2k", "8k"}, "4k"), QStringLiteral("2k"));
        QCOMPARE(PolyHavenProvider::pickResolution({"8k", "16k"}, "4k"), QStringLiteral("8k"));
        QCOMPARE(PolyHavenProvider::pickResolution({"1k", "4k"}, "4k"), QStringLiteral("4k"));
        QVERIFY(PolyHavenProvider::pickResolution({}, "4k").isEmpty());

        QUrl main;
        QString ext, why;
        QList<QPair<QString, QUrl>> extra;
        const QJsonObject hdri = doc(kJson9).object();
        QVERIFY(PolyHavenProvider::chooseFiles(hdri, 0, &main, &ext, &extra, &why));
        QCOMPARE(main.toString(), QStringLiteral("https://dl.polyhaven.org/a_4k.hdr"));
        QCOMPARE(ext, QStringLiteral("hdr"));

        const QJsonObject tex = doc(kJson10).object();
        QVERIFY(PolyHavenProvider::chooseFiles(tex, 1, &main, &ext, &extra, &why));
        QCOMPARE(main.toString(), QStringLiteral("https://dl.polyhaven.org/d_4k.jpg"));

        const QJsonObject model = doc(kJson11).object();
        extra.clear();
        QVERIFY(PolyHavenProvider::chooseFiles(model, 2, &main, &ext, &extra, &why));
        QCOMPARE(ext, QStringLiteral("gltf"));
        QCOMPARE(extra.size(), 2); // the http:// one is dropped
        QCOMPARE(extra.at(0).first, QStringLiteral("m.bin"));

        QVERIFY(!PolyHavenProvider::chooseFiles(QJsonObject(), 0, &main, &ext, &extra, &why));
        QVERIFY(!why.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TstPublicDomain)
#include "tst_publicdomain.moc"
