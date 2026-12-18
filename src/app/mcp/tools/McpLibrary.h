#pragma once

#include "app/mcp/tools/McpMarket.h"

#include <memory>

namespace dafin::assets {
class OnlineAssets;
}

namespace drift::mcp {

// The real McpLibraryBridge: the online asset library (providers, search, downloads) that the
// Stock Media, Audio, Stickers, Titles and 3D panels use, for the market toolbox and import_url.
std::unique_ptr<McpLibraryBridge> makeLibraryBridge(dafin::assets::OnlineAssets *assets);

} // namespace drift::mcp
