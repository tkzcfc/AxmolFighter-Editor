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
#include <string>

namespace editor
{
struct BehaviorTreeDocumentEditorTestAccess
{
    static ImGuiID canvasId(DocumentId id)
    {
        BehaviorTreeDocumentEditor::pushDocumentId(id);
        const auto result = ImGui::GetID("TreeCanvas");
        ImGui::PopID();
        return result;
    }

    static BehaviorTreeView* viewFor(BehaviorTreeDocumentEditor& editor, BehaviorTreeDocument& document)
    {
        return editor.viewFor(document);
    }

    static BehaviorTreeView* find(BehaviorTreeDocumentEditor& editor, DocumentId id)
    {
        const auto found = editor.m_views.find(id);
        return found == editor.m_views.end() ? nullptr : &found->second;
    }

    static std::size_t sessionCount(const BehaviorTreeDocumentEditor& editor) { return editor.m_views.size(); }

    static void finishInactive(BehaviorTreeDocumentEditor& editor, EditorContext& context, IEditorDocument* active)
    {
        editor.finishInactiveEdits(context, active);
    }

    static void documentClosed(BehaviorTreeDocumentEditor& editor, EditorContext& context, DocumentId id)
    {
        editor.onDocumentClosed(context, id);
    }
};
}  // namespace editor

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

TEST_CASE("BehaviorTree document sessions isolate sibling state and finish inactive gestures" *
          doctest::test_suite("BehaviorTreeDocumentEditor"))
{
    EditorContext context;
    BehaviorTreeDocumentEditor editor;
    auto& documents = context.documents();

    const auto workspace = fs::absolute(__FILE__).parent_path().parent_path().parent_path();
    auto first = std::make_unique<BehaviorTreeDocument>();
    REQUIRE_MESSAGE(first->open(workspace / "AxmolFighter-Config" / "ai_trees" / "monster.btree"), first->lastError());
    auto* firstDocument = static_cast<BehaviorTreeDocument*>(documents.openOrActivate(std::move(first)));
    REQUIRE(firstDocument != nullptr);
    const DocumentId firstId = firstDocument->documentId();

    SiblingTreeFile sibling;
    std::string message;
    REQUIRE_MESSAGE(BehaviorTreeDocument::createDefaultFile(sibling.path(), message), message);
    auto second = std::make_unique<BehaviorTreeDocument>();
    REQUIRE_MESSAGE(second->open(sibling.path()), second->lastError());
    auto* secondDocument = static_cast<BehaviorTreeDocument*>(documents.openOrActivate(std::move(second)));
    REQUIRE(secondDocument != nullptr);
    const DocumentId secondId = secondDocument->documentId();
    REQUIRE(firstId != secondId);

    auto* firstView = BehaviorTreeDocumentEditorTestAccess::viewFor(editor, *firstDocument);
    auto* secondView = BehaviorTreeDocumentEditorTestAccess::viewFor(editor, *secondDocument);
    REQUIRE(firstView != nullptr);
    REQUIRE(secondView != nullptr);
    REQUIRE(firstView != secondView);
    REQUIRE_FALSE(firstDocument->data().nodes.empty());
    REQUIRE_FALSE(secondDocument->data().nodes.empty());
    const auto firstNodeIt = std::find_if(firstDocument->data().nodes.begin(), firstDocument->data().nodes.end(),
                                          [&](const auto& node) { return node.id != firstDocument->data().rootId; });
    const auto secondNodeIt = std::find_if(secondDocument->data().nodes.begin(), secondDocument->data().nodes.end(),
                                           [&](const auto& node) { return node.id != secondDocument->data().rootId; });
    REQUIRE(firstNodeIt != firstDocument->data().nodes.end());
    REQUIRE(secondNodeIt != secondDocument->data().nodes.end());
    const int firstNode = firstNodeIt->id;
    const int secondNode = secondNodeIt->id;

    firstView->camera.zoom = 0.35f;
    firstView->camera.pan = {23, -41};
    firstView->selected = firstNode;
    firstView->feedback = "first document";
    secondView->camera.zoom = 2.25f;
    secondView->camera.pan = {-82, 17};
    secondView->selected = secondNode;
    secondView->feedback = "second document";
    const std::string traceHeader = "frame\tentity\ttreeId\tnodeId\tbranch\tstatus\n";
    REQUIRE(firstView->trace.parse(traceHeader + "0\t0\t" + std::to_string(firstDocument->data().id) + "\t" +
                                       std::to_string(firstNode) + "\t-1\tsuccess\n",
                                   firstDocument->data().id));
    REQUIRE(secondView->trace.parse(traceHeader + "0\t0\t" + std::to_string(secondDocument->data().id) + "\t" +
                                        std::to_string(secondNode) + "\t-1\tfailure\n",
                                    secondDocument->data().id));
    CHECK(BehaviorTreeDocumentEditorTestAccess::find(editor, firstId) == firstView);
    CHECK(BehaviorTreeDocumentEditorTestAccess::find(editor, secondId) == secondView);
    CHECK(firstView->camera.zoom == doctest::Approx(0.35f));
    CHECK(secondView->camera.zoom == doctest::Approx(2.25f));
    const char* firstTraceStatus = firstView->trace.status(firstNode);
    const char* secondTraceStatus = secondView->trace.status(secondNode);
    REQUIRE(firstTraceStatus != nullptr);
    REQUIRE(secondTraceStatus != nullptr);
    CHECK(std::string(firstTraceStatus) == "success");
    CHECK(std::string(secondTraceStatus) == "failure");

    const auto original = firstDocument->data();
    auto& editedNode = firstDocument->data().nodes.front();
    REQUIRE(firstDocument->beginEditTransaction());
    editedNode.comment = "pending old-document edit";
    editedNode.positioned = true;
    editedNode.x = 123.0f;
    firstDocument->markDirty();
    firstView->editingField = 42;
    firstView->dragging = firstNode;
    firstView->linkFrom = firstNode;
    BehaviorTreeDocumentEditorTestAccess::finishInactive(editor, context, secondDocument);

    CHECK(firstDocument->canUndo());
    CHECK_FALSE(secondDocument->canUndo());
    CHECK(firstView->editingField == 0);
    CHECK(firstView->dragging == 0);
    CHECK(firstView->linkFrom == 0);
    CHECK(firstDocument->data().nodes.front().comment == "pending old-document edit");
    CHECK(secondDocument->data().nodes.front().comment.empty());
    REQUIRE(firstDocument->undo());
    CHECK(firstDocument->data() == original);

    firstView->linkFrom = firstNode;
    const auto source = workspace / "AxmolFighter-Config" / "ai_trees" / "monster.btree";
    REQUIRE_MESSAGE(firstDocument->open(source), firstDocument->lastError());
    auto* reloadedView = BehaviorTreeDocumentEditorTestAccess::viewFor(editor, *firstDocument);
    REQUIRE(reloadedView != nullptr);
    CHECK(reloadedView == firstView);
    CHECK(reloadedView->linkFrom == 0);
    CHECK(reloadedView->camera.zoom == doctest::Approx(0.35f));
    CHECK(reloadedView->camera.pan.x == 23.0f);
    CHECK(reloadedView->camera.pan.y == -41.0f);
    CHECK(reloadedView->selected == firstNode);
    const char* reloadedTraceStatus = reloadedView->trace.status(firstNode);
    REQUIRE(reloadedTraceStatus != nullptr);
    CHECK(std::string(reloadedTraceStatus) == "success");
}

TEST_CASE("Closing a registered inactive BehaviorTree finalizes its edit and releases only its session" *
          doctest::test_suite("BehaviorTreeDocumentEditor"))
{
    EditorContext context;
    BehaviorTreeDocumentEditor editor;
    auto& documents = context.documents();
    const auto workspace = fs::absolute(__FILE__).parent_path().parent_path().parent_path();
    auto first = std::make_unique<BehaviorTreeDocument>();
    REQUIRE_MESSAGE(first->open(workspace / "AxmolFighter-Config" / "ai_trees" / "monster.btree"), first->lastError());
    auto* closingDocument = static_cast<BehaviorTreeDocument*>(documents.openOrActivate(std::move(first)));
    REQUIRE(closingDocument != nullptr);
    const DocumentId closingId = closingDocument->documentId();
    auto* closingView = BehaviorTreeDocumentEditorTestAccess::viewFor(editor, *closingDocument);
    REQUIRE(closingView != nullptr);

    SiblingTreeFile sibling;
    std::string message;
    REQUIRE_MESSAGE(BehaviorTreeDocument::createDefaultFile(sibling.path(), message), message);
    auto second = std::make_unique<BehaviorTreeDocument>();
    REQUIRE_MESSAGE(second->open(sibling.path()), second->lastError());
    auto* remainingDocument = static_cast<BehaviorTreeDocument*>(documents.openOrActivate(std::move(second)));
    REQUIRE(remainingDocument != nullptr);
    const DocumentId remainingId = remainingDocument->documentId();
    auto* remainingView = BehaviorTreeDocumentEditorTestAccess::viewFor(editor, *remainingDocument);
    REQUIRE(remainingView != nullptr);

    REQUIRE(closingDocument->beginEditTransaction());
    closingDocument->data().nodes.back().comment = "committed before close";
    closingDocument->markDirty();
    closingView->editingField = 17;
    BehaviorTreeDocumentEditorTestAccess::documentClosed(editor, context, closingId);

    CHECK(closingDocument->canUndo());
    CHECK(closingDocument->data().nodes.back().comment == "committed before close");
    CHECK(BehaviorTreeDocumentEditorTestAccess::find(editor, closingId) == nullptr);
    CHECK(BehaviorTreeDocumentEditorTestAccess::find(editor, remainingId) == remainingView);
    CHECK_FALSE(remainingDocument->canUndo());
    CHECK(remainingDocument->data().nodes.back().comment.empty());

    REQUIRE(documents.closeDocument(0, message, true));
    BehaviorTreeDocumentEditorTestAccess::documentClosed(editor, context, closingId);
    CHECK(BehaviorTreeDocumentEditorTestAccess::find(editor, remainingId) == remainingView);
    REQUIRE(documents.closeDocument(0, message));
    BehaviorTreeDocumentEditorTestAccess::documentClosed(editor, context, remainingId);
    CHECK(BehaviorTreeDocumentEditorTestAccess::sessionCount(editor) == 0);
}

TEST_CASE("BehaviorTree view sessions require registered IDs and reopen fresh after close" *
          doctest::test_suite("BehaviorTreeDocumentEditor"))
{
    HeadlessTreeGui gui;
    EditorContext context;
    BehaviorTreeDocumentEditor editor;
    auto& documents = context.documents();
    SiblingTreeFile file;
    std::string message;
    REQUIRE_MESSAGE(BehaviorTreeDocument::createDefaultFile(file.path(), message), message);

    auto unregistered = std::make_unique<BehaviorTreeDocument>();
    REQUIRE_MESSAGE(unregistered->open(file.path()), unregistered->lastError());
    auto* originalDocument = unregistered.get();
    CHECK_FALSE(static_cast<bool>(originalDocument->documentId()));
    CHECK(BehaviorTreeDocumentEditorTestAccess::viewFor(editor, *originalDocument) == nullptr);
    CHECK(BehaviorTreeDocumentEditorTestAccess::sessionCount(editor) == 0);

    originalDocument = static_cast<BehaviorTreeDocument*>(documents.openOrActivate(std::move(unregistered)));
    REQUIRE(originalDocument != nullptr);
    const DocumentId oldId = originalDocument->documentId();
    REQUIRE(static_cast<bool>(oldId));
    auto* oldView = BehaviorTreeDocumentEditorTestAccess::viewFor(editor, *originalDocument);
    REQUIRE(oldView != nullptr);
    REQUIRE(originalDocument->data().nodes.size() == 3);
    oldView->camera.zoom = 0.42f;
    oldView->camera.pan = {55, -29};
    oldView->selected = originalDocument->data().nodes.back().id;
    oldView->feedback = "stale view";
    REQUIRE(oldView->trace.parse("frame\tentity\ttreeId\tnodeId\tbranch\tstatus\n"
                                 "0\t0\t1\t2\t0\tsuccess\n",
                                 originalDocument->data().id));
    REQUIRE(oldView->trace.status(2) != nullptr);
    CHECK(std::string(oldView->trace.status(2)) == "success");
    oldView->linkFrom = 2;
    oldView->dragging = 3;
    oldView->editingField = 7;
    REQUIRE(originalDocument->beginEditTransaction());
    originalDocument->data().nodes.back().comment = "pending edit before close";
    originalDocument->markDirty();

    REQUIRE(documents.closeDocument(documents.activeIndex(), message, true));
    BehaviorTreeDocumentEditorTestAccess::documentClosed(editor, context, oldId);
    CHECK(BehaviorTreeDocumentEditorTestAccess::find(editor, oldId) == nullptr);
    auto reopened = std::make_unique<BehaviorTreeDocument>();
    REQUIRE_MESSAGE(reopened->open(file.path()), reopened->lastError());
    auto* reopenedDocument = static_cast<BehaviorTreeDocument*>(documents.openOrActivate(std::move(reopened)));
    REQUIRE(reopenedDocument != nullptr);
    const DocumentId newId = reopenedDocument->documentId();
    CHECK(newId != oldId);
    ImGui::NewFrame();
    ImGui::Begin("Content");
    CHECK(BehaviorTreeDocumentEditorTestAccess::canvasId(oldId) != BehaviorTreeDocumentEditorTestAccess::canvasId(newId));
    ImGui::End();
    ImGui::EndFrame();

    editor.onDeactivate(context);
    CHECK(BehaviorTreeDocumentEditorTestAccess::find(editor, oldId) == nullptr);
    auto* freshView = BehaviorTreeDocumentEditorTestAccess::viewFor(editor, *reopenedDocument);
    REQUIRE(freshView != nullptr);
    CHECK(freshView->camera.zoom == doctest::Approx(1.0f));
    CHECK(freshView->camera.pan.x == 0.0f);
    CHECK(freshView->camera.pan.y == 0.0f);
    CHECK(freshView->selected == reopenedDocument->data().rootId);
    CHECK(freshView->fit);
    CHECK(freshView->firstView);
    CHECK(freshView->feedback.empty());
    CHECK(freshView->validation.empty());
    CHECK(freshView->linkFrom == 0);
    CHECK(freshView->dragging == 0);
    CHECK(freshView->editingField == 0);
    CHECK(freshView->trace.status(2) == nullptr);
    CHECK_FALSE(reopenedDocument->isDirty());
    CHECK_FALSE(reopenedDocument->canUndo());
    CHECK(reopenedDocument->data().nodes.back().comment.empty());
}
}  // namespace
