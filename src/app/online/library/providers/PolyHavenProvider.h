#pragma once

#include "app/online/library/AssetProvider.h"

#include <QJsonObject>

// Dafin: Poly Haven (polyhaven.com), CC0 HDRIs, PBR textures and 3D models.
//   - HDRIs and textures show up as pictures (Image) and download as .hdr / diffuse .jpg; Dafin's
//     own reader (HdrImage) displays the .hdr / .exr ones, and a 360° sky clip can wear an HDRI.
//   - Models download as a glTF with the bin and texture files beside it (DownloadSpec::companions),
//     which GltfPackage packs into one .glb on import.
// The whole catalogue is one small JSON list, fetched once per session and filtered here.
// Poly Haven asks apps that show its content live to display "Powered by Poly Haven".

namespace dafin::assets {

class PolyHavenProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;
    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    RequestHandle download(const AssetItem &item, DownloadSpecCallback callback) override;
    QNetworkRequest getThumbnail(const AssetItem &item) const override;

    // `/assets?type=all` answer -> one page. category: "" | "hdris" | "textures".
    static SearchPage parseAssets(const QJsonObject &assets, AssetKind kind, const QString &category,
                                  const QString &query, int page, int pageSize);
    // `/files/<id>` answer -> what to fetch. `type` is the item's 0 = HDRI, 1 = texture, 2 = model.
    // False (with `why`) when the files list has nothing Dafin can use.
    static bool chooseFiles(const QJsonObject &files, int type, QUrl *main, QString *extension,
                            QList<QPair<QString, QUrl>> *companions, QString *why);
    // "1k", "2k", "4k" ... closest to `wanted` (an exact match first, then the nearest smaller, then larger).
    static QString pickResolution(const QStringList &available, const QString &wanted);

private:
    QJsonObject m_catalogue; // /assets?type=all, kept for the session
};

} // namespace dafin::assets
