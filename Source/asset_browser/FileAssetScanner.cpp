#include "asset_browser/FileAssetScanner.h"

#include "asset_browser/AssetScanContext.h"

namespace editor
{
void FileAssetScanner::scan(const AssetScanContext& context, std::vector<std::unique_ptr<Asset>>& output) const
{
    for (const std::filesystem::path& file : context.files())
    {
        if (context.isConsumed(file) || assetLowerExtension(file) == ".vf")
            continue;
        output.push_back(context.createFileAsset(file));
    }
}
}  // namespace editor
