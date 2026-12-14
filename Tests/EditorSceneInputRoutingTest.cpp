#include "core/EditorContext.h"
#include "features/combat/session/BoxEditorSessionService.h"
#include "documents/BoxDocument.h"
#include "documents/LayerDocument.h"
#include "modules/BoxTimelineModule.h"
#include "modules/SceneHierarchyModule.h"
#include "scene/SceneContentEditor.h"

#include "doctest/doctest.h"
#include "imgui.h"
#include "imgui_internal.h"

#include <memory>

namespace
{
class HeadlessSceneRouting
{
public:
    HeadlessSceneRouting() : m_previous(ImGui::GetCurrentContext()), m_context(ImGui::CreateContext())
    {
        ImGui::SetCurrentContext(m_context);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.DisplaySize = {1280, 720};
        io.DeltaTime = 1.0f / 60.0f;
        io.ConfigInputTrickleEventQueue = false;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.Fonts->AddFontDefault();
        io.AddMousePosEvent(850, 150);
    }

    ~HeadlessSceneRouting()
    {
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
        {
            texture->SetTexID(ImTextureID_Invalid);
            texture->SetStatus(ImTextureStatus_Destroyed);
        }
        ImGui::DestroyContext(m_context);
        ImGui::SetCurrentContext(m_previous);
    }

    template <typename Callback>
    void frame(Callback&& callback)
    {
        ImGui::NewFrame();
        callback();
        ImGui::Render();
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
        {
            if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates)
            {
                texture->SetTexID(static_cast<ImTextureID>(texture->UniqueID + 1));
                texture->SetStatus(ImTextureStatus_OK);
            }
            else if (texture->Status == ImTextureStatus_WantDestroy)
            {
                texture->SetTexID(ImTextureID_Invalid);
                texture->SetStatus(ImTextureStatus_Destroyed);
            }
        }
    }

private:
    ImGuiContext* m_previous;
    ImGuiContext* m_context;
};

enum class SceneKeyboardOwner
{
    Hierarchy,
    Canvas
};

// A nested selection exposes a second handler deleting the newly selected parent.
editor::LayerDocument& addRoutingDocument(editor::EditorContext& context)
{
    auto candidate = std::make_unique<editor::LayerDocument>();
    candidate->root().id = "root";
    candidate->root().name = "Root";
    auto& parent = candidate->root().children.emplace_back();
    parent.id = "branch";
    parent.name = "Branch";
    auto& child = parent.children.emplace_back();
    child.id = "selected-child";
    child.name = "Selected child";
    child.position = {12, 34};
    auto& sibling = candidate->root().children.emplace_back();
    sibling.id = "sibling";
    sibling.name = "Sibling";
    candidate->selectNode("selected-child");
    return static_cast<editor::LayerDocument&>(*context.documents().openOrActivate(std::move(candidate)));
}

class SceneRoutingPanels
{
public:
    SceneRoutingPanels(editor::EditorContext& context, editor::LayerDocument& document)
        : m_context(context), m_document(document)
    {}

    void draw(SceneKeyboardOwner owner, bool canvasFirst, bool textInput = false, bool requestFocus = true)
    {
        const auto hierarchy = [&] {
            ImGui::SetNextWindowPos({20, 20}, ImGuiCond_Always);
            ImGui::SetNextWindowSize({360, 600}, ImGuiCond_Always);
            if (requestFocus && owner == SceneKeyboardOwner::Hierarchy)
                ImGui::SetNextWindowFocus();
            m_hierarchy.onImGuiRender(m_context);
        };
        const auto canvas = [&] {
            ImGui::SetNextWindowPos({420, 20}, ImGuiCond_Always);
            ImGui::SetNextWindowSize({800, 600}, ImGuiCond_Always);
            if (requestFocus && owner == SceneKeyboardOwner::Canvas)
                ImGui::SetNextWindowFocus();
            ImGui::Begin("Routing Canvas");
            canvasHovered = ImGui::IsWindowHovered();
            canvasFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
            if (textInput)
            {
                ImGui::SetKeyboardFocusHere();
                ImGui::InputText("Node name", m_text, sizeof(m_text));
                textActive = ImGui::IsItemActive();
            }
            content.handleKeyboardInput(m_context, m_document, m_document.documentId(), {});
            ImGui::End();
        };
        if (canvasFirst)
        {
            canvas();
            hierarchy();
        }
        else
        {
            hierarchy();
            canvas();
        }
    }

    editor::SceneContentEditor content;
    bool canvasHovered = false;
    bool canvasFocused = false;
    bool textActive = false;

private:
    editor::EditorContext& m_context;
    editor::LayerDocument& m_document;
    editor::SceneHierarchyModule m_hierarchy;
    char m_text[64] = "Selected child";
};

void checkOriginalTree(const editor::LayerDocument& document)
{
    REQUIRE(document.root().children.size() == 2);
    CHECK(document.root().children[0].id == "branch");
    CHECK(document.root().children[1].id == "sibling");
    REQUIRE(document.root().children[0].children.size() == 1);
    const auto& child = document.root().children[0].children[0];
    CHECK(child.id == "selected-child");
    CHECK((child.position == editor::SceneVec2{12, 34}));
    CHECK(document.selectedNodeId() == "selected-child");
}
}  // namespace

TEST_CASE("Scene Delete has one focused owner while the canvas is hovered")
{
    for (const auto owner : {SceneKeyboardOwner::Hierarchy, SceneKeyboardOwner::Canvas})
    {
        for (const bool canvasFirst : {false, true})
        {
            CAPTURE(static_cast<int>(owner));
            CAPTURE(canvasFirst);
            HeadlessSceneRouting gui;
            editor::EditorContext context;
            auto& document = addRoutingDocument(context);
            SceneRoutingPanels panels(context, document);
            const auto draw = [&] { panels.draw(owner, canvasFirst); };
            gui.frame(draw);
            gui.frame(draw);
            REQUIRE(panels.canvasHovered);
            REQUIRE(panels.canvasFocused == (owner == SceneKeyboardOwner::Canvas));
            REQUIRE_FALSE(document.canUndo());

            auto& io = ImGui::GetIO();
            io.AddKeyEvent(ImGuiKey_Delete, true);
            gui.frame(draw);
            REQUIRE(document.root().children.size() == 2);
            CHECK(document.root().children[0].id == "branch");
            CHECK(document.root().children[0].children.empty());
            CHECK(document.root().children[1].id == "sibling");
            CHECK(document.selectedNodeId() == "branch");
            CHECK_FALSE(document.hasActiveUndoTransaction());

            // The same held Delete must not delete the parent on a repeat frame.
            io.DeltaTime = io.KeyRepeatDelay + 2 * io.KeyRepeatRate;
            gui.frame(draw);
            REQUIRE(document.root().children.size() == 2);
            REQUIRE(document.undo());
            checkOriginalTree(document);
            CHECK_FALSE(document.canUndo());
            gui.frame(draw);
            checkOriginalTree(document);
            CHECK_FALSE(document.canUndo());
        }
    }
}

TEST_CASE("Scene Delete is consumed before focus transfers to the second panel in the same frame")
{
    for (const bool canvasFirst : {false, true})
    {
        CAPTURE(canvasFirst);
        HeadlessSceneRouting gui;
        editor::EditorContext context;
        auto& document = addRoutingDocument(context);
        SceneRoutingPanels panels(context, document);
        const auto first = canvasFirst ? SceneKeyboardOwner::Canvas : SceneKeyboardOwner::Hierarchy;
        const auto second = canvasFirst ? SceneKeyboardOwner::Hierarchy : SceneKeyboardOwner::Canvas;
        const auto draw = [&] { panels.draw(first, canvasFirst); };
        gui.frame(draw);
        gui.frame(draw);
        REQUIRE(panels.canvasFocused == canvasFirst);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, true);
        gui.frame([&] { panels.draw(second, canvasFirst); });
        CHECK(panels.canvasFocused);
        CHECK((ImGui::GetCurrentContext()->NavWindow == ImGui::FindWindowByName("Routing Canvas")) == !canvasFirst);
        REQUIRE(document.root().children.size() == 2);
        CHECK(document.root().children[0].id == "branch");
        CHECK(document.root().children[0].children.empty());
        CHECK(document.selectedNodeId() == "branch");
        REQUIRE(document.undo());
        checkOriginalTree(document);
        CHECK_FALSE(document.canUndo());
    }
}

TEST_CASE("Scene canvas keeps its mouse capture through node drag and pan until release")
{
    for (const auto button : {ImGuiMouseButton_Left, ImGuiMouseButton_Middle})
    {
        CAPTURE(button);
        HeadlessSceneRouting gui;
        editor::EditorContext context;
        auto& document = addRoutingDocument(context);
        document.root().children[1].visible = false;
        document.root().children[0].anchor = {0, 0};
        document.root().children[0].position = {0, 0};
        document.selectedNode()->anchor = {0.5f, 0.5f};
        document.selectedNode()->size = {80, 80};
        editor::SceneContentEditor content;
        auto& session = content.sessionFor(document.documentId());
        ImGuiID item = 0;
        const auto draw = [&] {
            ImGui::SetNextWindowPos({420, 20});
            ImGui::SetNextWindowSize({800, 600});
            ImGui::Begin("Routing Canvas");
            ImGui::SetCursorScreenPos({500, 100});
            editor::SceneCanvasFrame frame{{500, 100}, {1100, 500}, {600, 400}, {800, 300}, session.pan, session.zoom};
            content.handleCanvasInput(context, document, document.documentId(), frame, {});
            item = ImGui::GetItemID();
            ImGui::End();
        };
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(812, 266);
        gui.frame(draw);
        gui.frame(draw);
        io.AddMouseButtonEvent(button, true);
        gui.frame(draw);
        REQUIRE(item != 0);
        REQUIRE(ImGui::GetActiveID() == item);
        REQUIRE(document.hasActiveUndoTransaction() == (button == ImGuiMouseButton_Left));
        io.AddMousePosEvent(842, 246);
        gui.frame(draw);
        REQUIRE(ImGui::GetActiveID() == item);
        if (button == ImGuiMouseButton_Left)
        {
            REQUIRE(document.hasActiveUndoTransaction());
            CHECK((document.selectedNode()->position == editor::SceneVec2{42, 54}));
        }
        else
        {
            CHECK(session.middlePan);
            CHECK(session.pan.x == 30);
            CHECK(session.pan.y == -20);
        }
        io.AddMouseButtonEvent(button, false);
        gui.frame(draw);
        CHECK(ImGui::GetActiveID() == 0);
        CHECK_FALSE(session.middlePan);
        CHECK_FALSE(document.hasActiveUndoTransaction());
        if (button == ImGuiMouseButton_Left)
            REQUIRE(document.undo());
        checkOriginalTree(document);
        CHECK_FALSE(document.canUndo());
    }
}

TEST_CASE("Text input ownership blocks scene Delete and arrow shortcuts")
{
    HeadlessSceneRouting gui;
    editor::EditorContext context;
    auto& document = addRoutingDocument(context);
    SceneRoutingPanels panels(context, document);
    const auto draw = [&] { panels.draw(SceneKeyboardOwner::Canvas, false, true); };
    gui.frame(draw);
    gui.frame(draw);
    REQUIRE(panels.textActive);
    auto& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiKey_Delete, true);
    io.AddKeyEvent(ImGuiKey_RightArrow, true);
    gui.frame(draw);
    CHECK(panels.textActive);
    checkOriginalTree(document);
    CHECK_FALSE(document.canUndo());
    CHECK_FALSE(document.hasActiveUndoTransaction());
}

TEST_CASE("Text-input and modal capture block focused scene shortcut handlers")
{
    for (const bool useModal : {false, true})
    {
        for (const auto focusedOwner : {SceneKeyboardOwner::Hierarchy, SceneKeyboardOwner::Canvas})
        {
            CAPTURE(static_cast<int>(focusedOwner));
            CAPTURE(useModal);
            HeadlessSceneRouting gui;
            editor::EditorContext context;
            auto& document = addRoutingDocument(context);
            SceneRoutingPanels panels(context, document);
            bool capture = false;
            bool openModal = true;
            bool modalVisible = false;
            const auto draw = [&] {
                if (!useModal)
                {
                    // Backends can request text input independently of an active item.
                    ImGui::GetIO().WantTextInput = capture;
                }
                else if (capture)
                {
                    ImGui::Begin("Modal host");
                    if (openModal)
                    {
                        ImGui::OpenPopup("Scene operation");
                        openModal = false;
                    }
                    modalVisible = ImGui::BeginPopupModal("Scene operation");
                    if (modalVisible)
                    {
                        ImGui::TextUnformatted("Waiting for a choice");
                        ImGui::EndPopup();
                    }
                    ImGui::End();
                    REQUIRE(modalVisible);
                }
                panels.draw(focusedOwner, false, false, !(useModal && capture));
            };
            gui.frame(draw);
            gui.frame(draw);
            capture = true;
            gui.frame(draw);
            auto& io = ImGui::GetIO();
            io.AddKeyEvent(ImGuiKey_Delete, true);
            io.AddKeyEvent(ImGuiKey_RightArrow, true);
            gui.frame(draw);
            checkOriginalTree(document);
            CHECK_FALSE(document.canUndo());
            CHECK_FALSE(document.hasActiveUndoTransaction());
        }
    }
}

TEST_CASE("Scene arrow held through undo waits for release before moving again")
{
    HeadlessSceneRouting gui;
    editor::EditorContext context;
    auto& document = addRoutingDocument(context);
    SceneRoutingPanels panels(context, document);
    const auto draw = [&] { panels.draw(SceneKeyboardOwner::Canvas, false); };
    gui.frame(draw);
    gui.frame(draw);
    auto& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiKey_RightArrow, true);
    gui.frame(draw);
    REQUIRE(document.selectedNode() != nullptr);
    REQUIRE(document.selectedNode()->position.x == 13);
    REQUIRE(document.hasActiveUndoTransaction());
    REQUIRE(document.undo());
    checkOriginalTree(document);

    io.DeltaTime = io.KeyRepeatDelay + 2 * io.KeyRepeatRate;
    gui.frame(draw);
    gui.frame(draw);
    checkOriginalTree(document);
    CHECK_FALSE(document.canUndo());
    CHECK_FALSE(document.hasActiveUndoTransaction());
    CHECK_FALSE(panels.content.sessionFor(document.documentId()).keyboardMoveTransactionActive);

    io.AddKeyEvent(ImGuiKey_RightArrow, false);
    gui.frame(draw);
    io.AddKeyEvent(ImGuiKey_RightArrow, true);
    gui.frame(draw);
    REQUIRE(document.selectedNode() != nullptr);
    CHECK(document.selectedNode()->position.x == 13);
    io.AddKeyEvent(ImGuiKey_RightArrow, false);
    gui.frame(draw);
    CHECK_FALSE(document.hasActiveUndoTransaction());
    REQUIRE(document.undo());
    checkOriginalTree(document);
    CHECK_FALSE(document.canUndo());
}

TEST_CASE("Box timeline ruler ignores foreign left-button input and accepts owned scrubbing")
{
    HeadlessSceneRouting gui;
    editor::EditorContext context;
    auto candidate = std::make_unique<editor::BoxDocument>();
    candidate->data().duration = 1000;
    candidate->data().tracks.push_back({"Hitbox", "hitbox", {{0, std::nullopt}}});
    auto& document = static_cast<editor::BoxDocument&>(*context.documents().openOrActivate(std::move(candidate)));

    auto session = std::make_shared<editor::BoxEditorSessionService>();
    context.services().add(session);
    session->bind(context.documents(), document, context.settings());
    session->setPlayheadMs(100);
    session->selectedTrack = 0;
    session->selectedKey = 0;

    editor::BoxTimelineEditor timeline;
    bool foreignWindowHovered = false;
    ImVec2 rulerPoint;
    ImVec2 rulerLaterPoint;
    bool rulerLocated = false;
    const auto draw = [&](bool coverRuler) {
        ImGui::SetNextWindowPos({40, 40}, ImGuiCond_Always);
        ImGui::SetNextWindowSize({1000, 600}, ImGuiCond_Always);
        ImGui::Begin("Box Timeline Test", nullptr, ImGuiWindowFlags_NoSavedSettings);
        ImGuiWindow* timelineWindow = ImGui::GetCurrentWindow();
        timeline.draw(context, document);
        // Inspect the real child/table layout instead of duplicating toolbar/font metrics.
        for (ImGuiWindow* child : ImGui::GetCurrentContext()->Windows)
        {
            if (child->ParentWindow != timelineWindow)
                continue;
            ImGuiTable* table = ImGui::GetCurrentContext()->Tables.GetByKey(child->GetID("BoxTimelineTable"));
            if (!table || table->ColumnsCount != 2)
                continue;
            const auto& column = table->Columns[1];
            const float y = child->DC.CursorStartPos.y + ImGui::GetStyle().CellPadding.y + 13.0f;
            rulerPoint = {column.WorkMinX + (column.WorkMaxX - column.WorkMinX) * 0.5f, y};
            rulerLaterPoint = {column.WorkMinX + (column.WorkMaxX - column.WorkMinX) * 0.75f, y};
            rulerLocated = true;
        }
        ImGui::End();

        if (coverRuler)
        {
            // This separate window starts the held pointer gesture away from the ruler.
            ImGui::SetNextWindowPos({1080, 360}, ImGuiCond_Always);
            ImGui::SetNextWindowSize({180, 80}, ImGuiCond_Always);
            ImGui::Begin("Foreign Pointer Owner", nullptr,
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar);
            foreignWindowHovered = ImGui::IsWindowHovered();
            ImGui::TextUnformatted("Another tool owns the pointer");
            ImGui::End();
        }
    };

    ImGui::GetIO().AddMousePosEvent(1120, 395);
    gui.frame([&] { draw(true); });
    gui.frame([&] { draw(true); });
    REQUIRE(rulerLocated);
    REQUIRE(foreignWindowHovered);
    REQUIRE(session->playheadMs() == 100);
    REQUIRE(session->selectedTrack == 0);

    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    gui.frame([&] { draw(true); });
    REQUIRE(foreignWindowHovered);
    ImGui::GetIO().AddMousePosEvent(rulerPoint.x, rulerPoint.y);
    gui.frame([&] { draw(true); });
    CHECK(session->playheadMs() == 100);
    CHECK(session->selectedTrack == 0);
    CHECK(session->selectedKey == 0);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    gui.frame([&] { draw(true); });

    // An ordinary press that begins on the ruler still scrubs and clears track selection.
    gui.frame([&] { draw(false); });
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    gui.frame([&] { draw(false); });
    CHECK(session->playheadMs() != 100);
    CHECK(session->selectedTrack == -1);
    const auto firstScrubTime = session->playheadMs();
    ImGui::GetIO().AddMousePosEvent(rulerLaterPoint.x, rulerLaterPoint.y);
    gui.frame([&] { draw(false); });
    CHECK(session->playheadMs() > firstScrubTime);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    gui.frame([&] { draw(false); });
}
