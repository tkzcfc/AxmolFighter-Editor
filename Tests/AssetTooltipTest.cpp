#include "asset_browser/Asset.h"
#include "doctest/doctest.h"
#include "imgui_internal.h"

TEST_CASE("Asset tooltip measures long origin paths consistently from its first visible frame")
{
    auto* previous = ImGui::GetCurrentContext();
    auto* context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1280, 720};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.Fonts->AddFontDefault();
    editor::Asset asset(editor::AssetKind::Unknown);
    asset.displayName = "sample";
    asset.origins.push_back({"content", std::string(110, 'a') + "/sample.png", false});
    ImVec2 firstSize{};
    int visible = 0;
    for (int frame = 0; frame < 5; ++frame)
    {
        ImGui::NewFrame();
        asset.drawTooltip();
        ImGui::Render();
        for (const auto* window : context->Windows)
        {
            if (!(window->Flags & ImGuiWindowFlags_Tooltip) || !window->Active || window->Hidden)
                continue;
            if (visible++ == 0)
                firstSize = window->Size;
            CHECK(window->Size.x == firstSize.x);
            CHECK(window->Size.y == firstSize.y);
            CHECK(window->Size.y < io.DisplaySize.y / 2);
        }
    }
    CHECK(visible >= 2);
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previous);
}
