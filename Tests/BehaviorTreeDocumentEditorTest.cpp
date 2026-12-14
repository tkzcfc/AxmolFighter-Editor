#include "app/BuiltinDocumentFeatures.h"
#include "core/EditorContext.h"
#include "document_editors/BehaviorTreeDocumentEditor.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "documents/BehaviorTreeDocument.h"
#include "doctest/doctest.h"
#include "imgui.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <memory>

namespace
{
namespace fs = std::filesystem;
using namespace editor;

class SiblingTreeFile
{
public:
    SiblingTreeFile()
    {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        m_path = fs::temp_directory_path() / ("tree-view-" + std::to_string(stamp)) / "second.btree";
        REQUIRE(fs::create_directory(m_path.parent_path()));
    }
    ~SiblingTreeFile()
    {
        std::error_code ignored;
        fs::remove(m_path, ignored);
        fs::remove(m_path.parent_path(), ignored);
    }
    const fs::path& path() const { return m_path; }

private:
    fs::path m_path;
};

class HeadlessTreeGui
{
public:
    HeadlessTreeGui()
    {
        ImGui::SetCurrentContext(m_context);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.DisplaySize = {1680, 960};
        io.DeltaTime = 1.0f / 60.0f;
        // ImGui 1.92 动态烘焙画布缩放需要的字号。只检查 CPU 绘制数据，不创建系统窗口或 GPU 纹理。
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.Fonts->AddFontDefault();
    }

    ~HeadlessTreeGui()
    {
        for (auto* texture : ImGui::GetPlatformIO().Textures)
        {
            texture->SetTexID(ImTextureID_Invalid);
            texture->SetStatus(ImTextureStatus_Destroyed);
        }
        ImGui::DestroyContext(m_context);
        ImGui::SetCurrentContext(m_previous);
    }

    ImVec2 frame(EditorContext& context, IDocumentEditor& editor)
    {
        auto& document = *context.documents().activeDocument();
        ImGui::NewFrame();
        editor.update(context, document, ImGui::GetIO().DeltaTime);

        constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({1260, 960});
        ImGui::Begin("Content", nullptr, flags);
        // 与工具栏共用字体度量和间距，点击目标不依赖桌面 DPI 或汉字字形宽度。
        ImVec2 layoutButton = ImGui::GetCursorScreenPos();
        const auto& style = ImGui::GetStyle();
        for (const char* label : {"+ 添加", "复制", "删除"})
            layoutButton.x += ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x + style.ItemSpacing.x;
        layoutButton.x += ImGui::CalcTextSize("自动布局").x * 0.5f + style.FramePadding.x;
        layoutButton.y += ImGui::GetFrameHeight() * 0.5f;
        const auto contentStart = ImGui::GetWindowDrawList()->VtxBuffer.Size;
        editor.drawContent(context, document);
        CHECK(ImGui::GetWindowDrawList()->VtxBuffer.Size > contentStart);
        ImGui::End();

        ImGui::SetNextWindowPos({1260, 0});
        ImGui::SetNextWindowSize({420, 960});
        ImGui::Begin("Inspector", nullptr, flags);
        const auto inspectorStart = ImGui::GetWindowDrawList()->VtxBuffer.Size;
        editor.drawInspector(context, document);
        CHECK(ImGui::GetWindowDrawList()->VtxBuffer.Size > inspectorStart);
        ImGui::End();
        ImGui::Render();

        const auto* draw = ImGui::GetDrawData();
        REQUIRE(draw != nullptr);
        CHECK(draw->Valid);
        CHECK(draw->TotalVtxCount > 0);
        CHECK(draw->TotalIdxCount > 0);
        // Content、节点画布子窗口、Inspector 均须进入最终绘制列表。
        CHECK(draw->CmdListsCount >= 3);
        REQUIRE(draw->Textures != nullptr);
        CHECK_FALSE(draw->Textures->empty());
        for (auto* texture : *draw->Textures)
        {
            if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates)
            {
                CHECK(texture->Pixels != nullptr);
                texture->SetTexID(static_cast<ImTextureID>(texture->UniqueID + 1));
                texture->SetStatus(ImTextureStatus_OK);
            }
            else if (texture->Status == ImTextureStatus_WantDestroy)
            {
                texture->SetTexID(ImTextureID_Invalid);
                texture->SetStatus(ImTextureStatus_Destroyed);
            }
        }
        return layoutButton;
    }

private:
    ImGuiContext* m_previous = ImGui::GetCurrentContext();
    ImGuiContext* m_context = ImGui::CreateContext();
};

TEST_CASE("Render monster, undo layout and close a sibling tab" * doctest::test_suite("BehaviorTreeDocumentEditor"))
{
    HeadlessTreeGui gui;
    EditorContext context;
    DocumentEditorRegistry registry;
    registerBuiltinDocumentEditors(registry);
    auto& documents = context.documents();
    const auto workspace = fs::absolute(__FILE__).parent_path().parent_path().parent_path();
    const auto source = workspace / "AxmolFighter-Config" / "ai_trees" / "monster.btree";
    auto monster = std::make_unique<BehaviorTreeDocument>();
    REQUIRE_MESSAGE(monster->open(source), monster->lastError());
    auto& first = *monster;
    const auto original = first.data();
    REQUIRE_FALSE(original.nodes.empty());
    documents.openOrActivate(std::move(monster));
    auto* editor = registry.find(first);
    REQUIRE(dynamic_cast<BehaviorTreeDocumentEditor*>(editor) != nullptr);

    const auto button = gui.frame(context, *editor);
    auto& io = ImGui::GetIO();
    io.AddMousePosEvent(button.x, button.y);
    gui.frame(context, *editor);
    CHECK(first.data() == original);
    CHECK_FALSE(first.isDirty());
    CHECK_FALSE(first.canUndo());

    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    gui.frame(context, *editor);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    gui.frame(context, *editor);
    REQUIRE(first.isDirty());
    CHECK(std::all_of(first.data().nodes.begin(), first.data().nodes.end(), [](const auto& node) {
        return node.positioned;
    }));
    REQUIRE(first.undo());
    CHECK(first.data() == original);
    CHECK_FALSE(first.isDirty());
    CHECK_FALSE(first.canUndo());

    SiblingTreeFile sibling;
    const auto& path = sibling.path();
    std::string message;
    REQUIRE_MESSAGE(BehaviorTreeDocument::createDefaultFile(path, message), message);
    auto second = std::make_unique<BehaviorTreeDocument>();
    REQUIRE_MESSAGE(second->open(path), second->lastError());
    REQUIRE(registry.find(*second) == editor);
    documents.openOrActivate(std::move(second));
    gui.frame(context, *editor);
    CHECK_FALSE(documents.activeDocument()->isDirty());
    REQUIRE(documents.closeDocument(1, message));
    REQUIRE(documents.activeDocument() == &first);
    gui.frame(context, *editor);
    CHECK(first.data() == original);
    CHECK_FALSE(first.isDirty());
    CHECK(first.canRedo());
    REQUIRE(documents.closeDocument(0, message));
    editor->onDeactivate(context);
}
}  // namespace
