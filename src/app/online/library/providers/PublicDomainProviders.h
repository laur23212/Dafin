#pragma once

#include "app/online/library/AssetProvider.h"

// Dafin: public-domain and open-licence collections from museums and archives, each with a
// section of its own in Stock Media (ProviderInfo::ownSection), the same model as NASA.
//
//   Met Museum          CC0 pictures of public-domain works, no key.
//   Smithsonian         CC0 pictures (api.data.gov key; the shared DEMO_KEY works at a low rate).
//   Library of Congress Photographs, only those whose rights advisory clears reuse.
//   Europeana           European archives: pictures, films and sound with an open licence (a key;
//                       the public demo key works at a low rate).
//   Cleveland Museum    CC0 pictures of its open-access works, no key.
//   Art Institute       Public-domain pictures from the Art Institute of Chicago, no key.
//
// Each provider's parse() is a pure function of the JSON it receives, so tests feed it stored answers.

namespace dafin::assets {

class MetMuseumProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;
    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    // One object record -> a card, or nothing when it has no picture or is not public domain.
    static bool parseObject(const QJsonObject &object, AssetItem *out);
};

class SmithsonianProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;
    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    static SearchPage parse(const QJsonDocument &doc, int start, int rows);
};

class LibraryOfCongressProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;
    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    static SearchPage parse(const QJsonDocument &doc);
    // True when a rights advisory says the picture may be used freely.
    static bool rightsAreCleared(const QString &advisory);
};

class EuropeanaProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;
    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    static SearchPage parse(const QJsonDocument &doc, AssetKind wanted, int start, int rows);
    // "http://creativecommons.org/licenses/by/4.0/" -> "CC BY 4.0"; empty for anything not open.
    static QString licenseName(const QString &rightsUrl);
};

class ClevelandMuseumProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;
    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    static SearchPage parse(const QJsonDocument &doc, int skip, int limit);
};

class ArtInstituteChicagoProvider : public AssetProvider
{
public:
    using AssetProvider::AssetProvider;
    ProviderInfo info() const override;
    RequestHandle search(const SearchRequest &request, SearchCallback callback) override;
    static SearchPage parse(const QJsonDocument &doc);
};

} // namespace dafin::assets
