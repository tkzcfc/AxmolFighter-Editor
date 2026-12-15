#include "modules/AssetPreviewModule.h"
#include "framework/documents/IEditorDocument.h"

#include "asset_browser/Asset.h"
#include "asset_browser/AssetBrowserService.h"
#include "asset_browser/AssetSelectionService.h"
#include "core/EditorContext.h"
#include "core/ProjectSettings.h"
#include "framework/panels/PanelCatalog.h"
#include "imgui.h"

namespace editor
{
AssetPreviewModule::AssetPreviewModule() : PanelModule(panel_id::AssetPreview) {}

void AssetPreviewModule::drawContent(EditorContext& context)
{
    const auto selection = context.services().get<AssetSelectionService>();
    const auto browser = context.services().get<AssetBrowserService>();
    if (!selection || !browser)
    {
        ImGui::TextDisabled("Asset preview service is not available.");
        return;
    }

    if (!selection->hasSelection())
    {
        ImGui::TextDisabled("No asset selected.");
        return;
    }

    const std::filesystem::path root = assetRoot(context);
    browser->rootAsset(root);
    if (browser->isScanning())
    {
        ImGui::TextDisabled("Scanning assets...");
        return;
    }
    const Asset* asset = browser->findAsset(selection->selectedAssetPath());
    if (!asset)
    {
        ImGui::TextDisabled("Selected asset is no longer available.");
        ImGui::TextWrapped("%s", IEditorDocument::pathText(selection->selectedAssetPath()).c_str());
        return;
    }

    ImGui::TextUnformatted(asset->displayName.c_str());
    ImGui::TextDisabled("%s", IEditorDocument::pathText(asset->relativePath).c_str());
    drawAssetOrigins(*asset);
    ImGui::Separator();
    asset->drawPreview(context, ImGui::GetContentRegionAvail());
}

std::filesystem::path AssetPreviewModule::assetRoot(EditorContext& context) const
{
    return context.settings().resolvedResourceRoot();
}
}  // namespace editor
