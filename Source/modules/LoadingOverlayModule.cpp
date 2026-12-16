#include "modules/LoadingOverlayModule.h"

#include "asset_browser/AssetBrowserService.h"
#include "core/EditorContext.h"
#include "imgui.h"

namespace editor
{
void LoadingOverlayModule::onAttach(EditorContext&) {}

void LoadingOverlayModule::onDetach(EditorContext&) {}

void LoadingOverlayModule::onUpdate(EditorContext&, float) {}

void LoadingOverlayModule::onImGuiRender(EditorContext& context)
{
    auto browser = context.services().get<AssetBrowserService>();
    if (!browser || !browser->isScanning())
        return;

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.55f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    constexpr ImGuiWindowFlags overlayFlags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNav;

    ImGui::Begin("##GlobalLoadingOverlay", nullptr, overlayFlags);

    // The directory count is unknown until traversal finishes.
    const float cardWidth = ImGui::GetFontSize() * 19.0f;
    const float cardHeight = ImGui::GetTextLineHeightWithSpacing() * 2 + ImGui::GetStyle().WindowPadding.y * 2;
    const ImVec2 windowSize = ImGui::GetWindowSize();
    ImGui::SetCursorPos(ImVec2((windowSize.x - cardWidth) * 0.5f, (windowSize.y - cardHeight) * 0.5f));
    if (ImGui::BeginChild("##LoadingCard", ImVec2(cardWidth, cardHeight), true))
    {
        ImGui::TextUnformatted("Scanning assets...");
        ImGui::Text("Folders scanned: %zu", browser->scanCompleted());
    }
    ImGui::EndChild();

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}
}  // namespace editor
