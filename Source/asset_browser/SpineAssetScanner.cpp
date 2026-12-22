#include "asset_browser/SpineAssetScanner.h"
#include "framework/documents/IEditorDocument.h"

#include "asset_browser/AssetScanContext.h"
#include "asset_browser/SpineAsset.h"

#include <system_error>

namespace editor
{
void SpineAssetScanner::scan(AssetScanContext& context, std::vector<std::unique_ptr<Asset>>& output) const
{
    for (std::size_t index = 0; index < context.fileCount(); ++index)
    {
        const std::filesystem::path& file = context.file(index);
        const std::string& extension = context.lowerExtension(index);
        if ((extension != ".json" && extension != ".skel") || context.isConsumed(index))
            continue;

        const auto atlas = context.findSibling(IEditorDocument::pathText(file.stem()) + ".atlas");
        if (!atlas)
            continue;
        const std::filesystem::path& atlasPath = context.file(*atlas);
        const auto texture = context.findSibling(IEditorDocument::pathText(file.stem()) + ".png");

        std::error_code error;
        auto spine          = std::make_unique<SpineAsset>();
        spine->absolutePath = file.lexically_normal();
        spine->relativePath = context.relativePath(spine->absolutePath);
        spine->primaryFile  = spine->relativePath;
        spine->name         = IEditorDocument::pathText(file.filename());
        spine->displayName  = spine->name;
        spine->atlasPath    = context.relativePath(atlasPath);
        spine->sizeBytes    = std::filesystem::file_size(spine->absolutePath, error);
        if (error)
            spine->sizeBytes = 0;
        spine->relatedFiles.push_back(context.relativePath(atlasPath));
        context.consume(index);
        context.consume(*atlas);
        if (texture)
        {
            spine->relatedFiles.push_back(context.relativePath(context.file(*texture)));
            context.consume(*texture);
        }
        output.push_back(std::move(spine));
    }
}
}  // namespace editor
