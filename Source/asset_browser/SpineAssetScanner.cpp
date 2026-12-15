#include "asset_browser/SpineAssetScanner.h"
#include "framework/documents/IEditorDocument.h"

#include "asset_browser/AssetScanContext.h"
#include "asset_browser/SpineAsset.h"

#include <system_error>

namespace editor
{
void SpineAssetScanner::scan(const AssetScanContext& context, std::vector<std::unique_ptr<Asset>>& output) const
{
    for (const std::filesystem::path& file : context.files())
    {
        const std::string extension = assetLowerExtension(file);
        if ((extension != ".json" && extension != ".skel") || context.isConsumed(file))
            continue;

        const std::filesystem::path atlasPath = context.findSibling(IEditorDocument::pathText(file.stem()) + ".atlas");
        if (atlasPath.empty())
            continue;

        const std::filesystem::path texturePath = context.findSibling(IEditorDocument::pathText(file.stem()) + ".png");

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
        context.consume(file);
        context.consume(atlasPath);
        if (!texturePath.empty())
        {
            spine->relatedFiles.push_back(context.relativePath(texturePath));
            context.consume(texturePath);
        }
        output.push_back(std::move(spine));
    }
}
}  // namespace editor
