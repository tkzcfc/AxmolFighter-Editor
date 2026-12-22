#include "asset_browser/FileAssetScanner.h"

#include "asset_browser/AssetScanContext.h"

namespace editor
{
void FileAssetScanner::scan(AssetScanContext& context, std::vector<std::unique_ptr<Asset>>& output) const
{
    for (std::size_t index = 0; index < context.fileCount(); ++index)
    {
        const std::filesystem::path& file = context.file(index);
        if (context.isConsumed(index) || context.lowerExtension(index) == ".vf")
            continue;
        output.push_back(context.createFileAsset(index));
    }
}
}  // namespace editor
