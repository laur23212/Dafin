#pragma once

#include "app/online/library/AssetProvider.h"

namespace dafin::assets {

// Coverr stock video. Free API key (50 requests an hour on the free tier), sent as a Bearer
// header. Terms: show where the videos come from with Coverr's clickable logo/link.
// https://api.coverr.co/docs/
class CoverrProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;

    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;

    // Pure parsing, unit-tested without the network. `page` is 1-based.
    static SearchPage parse(const QJsonDocument &doc, int page, int pageSize);
};

} // namespace dafin::assets
