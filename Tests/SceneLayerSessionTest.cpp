#include "TestTempDirectory.h"
#include "core/EditorContext.h"
#include "doctest/doctest.h"
#include "framework/documents/DocumentRegistry.h"
#include "documents/LayerDocument.h"
#include "document_editors/LayerDocumentEditor.h"
#include "editor_properties/EditorProperty.h"
#include "layer/ShapeEditCanvasTool.h"
#include "scene/SceneContentEditor.h"
#include "scene/SceneHierarchyDragPayload.h"
#include "scene/SceneNodeClipboardService.h"
#include "scene/canvas/NodeSelectCanvasTool.h"
#include "imgui.h"

#include <memory>
#include <string>

namespace
{
class HeadlessSceneInput
{
public:
    HeadlessSceneInput() : m_previous(ImGui::GetCurrentContext()), m_context(ImGui::CreateContext())
    {
        ImGui::SetCurrentContext(m_context);
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.DisplaySize = {1280.0f, 720.0f};
        io.DeltaTime = 1.0f / 60.0f;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.Fonts->AddFontDefault();
    }

    ~HeadlessSceneInput()
    {
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
        {
            texture->SetTexID(ImTextureID_Invalid);
            texture->SetStatus(ImTextureStatus_Destroyed);
        }
        ImGui::DestroyContext(m_context);
        ImGui::SetCurrentContext(m_previous);
    }

    void mousePosition(const ImVec2& position)
    {
        ImGui::GetIO().AddMousePosEvent(position.x, position.y);
    }

    void leftButton(bool down)
    {
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, down);
    }

    template <typename Callback>
    void frame(Callback&& callback)
    {
        ImGui::NewFrame();
        callback();
        ImGui::EndFrame();
    }

private:
    ImGuiContext* m_previous = nullptr;
    ImGuiContext* m_context = nullptr;
};

editor::SceneCanvasContext nodeCanvas()
{
    return {{}, {}, {640.0f, 480.0f}, true, 1.0f, editor::NodeSelectCanvasTool::kId, nullptr,
            [](const ImVec2& point) { return point; }, [](const ImVec2& point) { return point; }};
}

editor::SceneCanvasContext shapeCanvas()
{
    editor::SceneCanvasContext canvas = nodeCanvas();
    canvas.activeToolId = editor::ShapeEditCanvasTool::kId;
    return canvas;
}
}  // namespace

TEST_CASE("Frame variable drafts and errors belong to one layer and node across switches, reload and reopen")
{
    editor::SceneContentEditor content;
    const editor::DocumentId first{11}, second{12}, reopened{13};
    auto& session = content.sessionFor(first);
    auto& draft = session.inspector.previewVariablesByNode["same-node"];
    draft.keys["speed"] = "unfinished";
    draft.error = "Variable name already exists.";
    auto& other = content.sessionFor(second).inspector.previewVariablesByNode["same-node"];
    CHECK(other.keys.empty());
    CHECK(other.error.empty());
    other.keys["speed"] = "other";
    auto& sibling = session.inspector.previewVariablesByNode["sibling"];
    CHECK(sibling.keys.empty());
    CHECK(sibling.error.empty());
    sibling.keys["speed"] = "sibling";
    CHECK(content.sessionFor(first).inspector.previewVariablesByNode.at("same-node").keys.at("speed") == "unfinished");
    CHECK_FALSE(draft.error.empty());
    session.resetForReload(2);
    CHECK(session.inspector.previewVariablesByNode.empty());
    CHECK(other.keys.at("speed") == "other");
    content.onDocumentClosed(second);
    CHECK_FALSE(content.hasSession(second));
    CHECK(content.sessionFor(reopened).inspector.previewVariablesByNode.empty());
}

TEST_CASE("Scene content sessions keep view, tools, and preview state isolated by document ID")
{
    editor::SceneContentEditor content;
    const editor::DocumentId firstId{41};
    const editor::DocumentId secondId{42};

    editor::SceneContentSessionState& first = content.sessionFor(firstId);
    editor::SceneContentSessionState& second = content.sessionFor(secondId);
    first.activeToolId = "shape.edit";
    first.zoom = 0.5f;
    first.pan = ImVec2(12.0f, -8.0f);
    first.keyboardMoveTransactionActive = true;

    CHECK(&first != &second);
    CHECK(&first.previewRuntime != &second.previewRuntime);
    CHECK(&first.nodeSelectTool != &second.nodeSelectTool);
    CHECK(second.activeToolId == "node.select");
    CHECK(second.zoom == 1.0f);
    CHECK(second.pan.x == 0.0f);
    CHECK(second.pan.y == 0.0f);
    CHECK_FALSE(second.keyboardMoveTransactionActive);

    content.onDocumentClosed(firstId);
    CHECK_FALSE(content.hasSession(firstId));
    CHECK(content.hasSession(secondId));
}

TEST_CASE("Scene node clipboard uses document identity and survives closing its source")
{
    const editor::test::TestTempDirectory files;
    const auto sourcePath = files.file("source.layer");
    const auto targetPath = files.file("target.layer");
    std::string message;
    REQUIRE_MESSAGE(editor::LayerDocument::createDefaultFile(sourcePath, message), message);
    REQUIRE_MESSAGE(editor::LayerDocument::createDefaultFile(targetPath, message), message);

    editor::DocumentRegistry registry;
    auto sourceCandidate = std::make_unique<editor::LayerDocument>();
    REQUIRE_MESSAGE(sourceCandidate->open(sourcePath), sourceCandidate->lastError());
    auto* source = static_cast<editor::LayerDocument*>(registry.openOrActivate(std::move(sourceCandidate)));
    REQUIRE(source != nullptr);

    auto targetCandidate = std::make_unique<editor::LayerDocument>();
    REQUIRE_MESSAGE(targetCandidate->open(targetPath), targetCandidate->lastError());
    auto* target = static_cast<editor::LayerDocument*>(registry.openOrActivate(std::move(targetCandidate)));
    REQUIRE(target != nullptr);
    REQUIRE(source->documentId() != target->documentId());

    editor::SceneNode* original = source->addChildNode("root");
    REQUIRE(original != nullptr);
    original->position = {27.0f, 35.0f};
    const std::string originalId = original->id;
    const editor::DocumentId sourceId = source->documentId();
    editor::SceneNodeClipboardService clipboard;

    REQUIRE(clipboard.copyNode(*source, sourceId, originalId));
    REQUIRE(clipboard.pasteNode(*source, sourceId));
    REQUIRE(source->selectedNode() != nullptr);
    CHECK((source->selectedNode()->position == editor::SceneVec2{43.0f, 19.0f}));

    REQUIRE(registry.closeDocument(0, message, true));
    CHECK(clipboard.hasNode());
    REQUIRE(clipboard.pasteNode(*target, target->documentId()));
    REQUIRE(target->selectedNode() != nullptr);
    CHECK((target->selectedNode()->position == editor::SceneVec2{27.0f, 35.0f}));
    auto reopened = std::make_unique<editor::LayerDocument>();
    REQUIRE(reopened->open(sourcePath));
    auto* replacement = static_cast<editor::LayerDocument*>(registry.openOrActivate(std::move(reopened)));
    REQUIRE(replacement->documentId() != sourceId);
    REQUIRE(clipboard.pasteNode(*replacement, replacement->documentId()));
    CHECK((replacement->selectedNode()->position == editor::SceneVec2{27.0f, 35.0f}));
}

TEST_CASE("Scene hierarchy drag payloads identify their source document")
{
    const editor::DocumentId sourceId{9};
    const editor::DocumentId targetId{10};
    const std::vector<char> bytes = editor::encodeSceneHierarchyNodeDragPayload(sourceId, "node.12");
    editor::SceneHierarchyNodeDragPayload payload;

    REQUIRE(editor::decodeSceneHierarchyNodeDragPayload(bytes.data(), static_cast<int>(bytes.size()), payload));
    CHECK(payload.sourceDocumentId == sourceId);
    CHECK(payload.nodeId == "node.12");
    CHECK(editor::isSceneHierarchyNodeDragFromDocument(payload, sourceId));
    CHECK_FALSE(editor::isSceneHierarchyNodeDragFromDocument(payload, targetId));

    const char malformed[] = "node.12";
    CHECK_FALSE(editor::decodeSceneHierarchyNodeDragPayload(malformed, sizeof(malformed), payload));
}

TEST_CASE("Layer document reloads advance the preview content revision without changing document identity")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("reload.layer");
    std::string message;
    REQUIRE_MESSAGE(editor::LayerDocument::createDefaultFile(path, message), message);

    editor::DocumentRegistry registry;
    auto candidate = std::make_unique<editor::LayerDocument>();
    REQUIRE(candidate->open(path));
    auto& document = static_cast<editor::LayerDocument&>(*registry.openOrActivate(std::move(candidate)));
    const auto id = document.documentId();
    const std::uint64_t firstRevision = document.loadRevision();
    REQUIRE(document.beginUndoTransaction());
    const auto generation = document.transactionGeneration();
    REQUIRE_MESSAGE(document.open(path), document.lastError());
    CHECK_FALSE(document.hasActiveUndoTransaction());
    CHECK(document.transactionGeneration() != generation);
    CHECK(document.loadRevision() > firstRevision);
    CHECK(document.documentId() == id);
}

TEST_CASE("InspectorPropertyEdit loses write access after undo even when the same property is edited again")
{
    editor::LayerDocument layer;
    editor::SceneNodeInspectorState inspector;
    const auto original = layer.root().name;
    const editor::InspectorPropertyEdit prepared(layer, inspector, "root.name");
    REQUIRE(prepared.canWrite());
    const auto generation = layer.transactionGeneration();
    inspector.activeEditKey = "root.name";
    inspector.transactionGeneration = generation;
    const editor::InspectorPropertyEdit held(layer, inspector, "root.name");
    REQUIRE(held.canWrite());
    layer.root().name = "Held";
    layer.markDirty();
    REQUIRE(layer.undo());
    REQUIRE(layer.root().name == original);
    REQUIRE_FALSE(held.canWrite());

    REQUIRE(layer.beginUndoTransaction());
    const auto replacement = layer.transactionGeneration();
    REQUIRE(replacement != generation);
    layer.root().name = "Replacement";
    layer.markDirty();
    const editor::InspectorPropertyEdit staleInput(layer, inspector, "root.name");
    CHECK_FALSE(staleInput.canWrite());
    CHECK(inspector.activeEditKey.empty());
    REQUIRE_FALSE(prepared.canWrite());
    CHECK_FALSE(prepared.finish(true).changed);
    inspector.activeEditKey = "root.name";
    inspector.transactionGeneration = replacement;
    REQUIRE_FALSE(held.canWrite());
    CHECK_FALSE(held.finish(true).changed);
    REQUIRE(inspector.ownsEdit(layer));
    REQUIRE(layer.transactionGeneration() == replacement);
    CHECK(layer.root().name == "Replacement");
    inspector.finishEdit(layer);
    REQUIRE(layer.undo());
    CHECK(layer.root().name == original);
    CHECK_FALSE(layer.canUndo());
}

TEST_CASE("InspectorPropertyEdit respects contention and a fresh property can write after release")
{
    editor::LayerDocument layer;
    editor::SceneNodeInspectorState inspector;
    REQUIRE(layer.beginUndoTransaction());
    const auto owner = layer.transactionGeneration();
    SUBCASE("another inspector property owns the transaction")
    {
        inspector.activeEditKey = "root.name";
        inspector.transactionGeneration = owner;
    }
    SUBCASE("a non-inspector edit owns the transaction") {}

    const editor::InspectorPropertyEdit blocked(layer, inspector, "root.position");
    REQUIRE_FALSE(blocked.canWrite());
    CHECK_FALSE(blocked.finish(true).changed);
    REQUIRE(layer.ownsUndoTransaction(owner));
    layer.cancelUndoTransaction();
    inspector.clearEdit();

    const editor::InspectorPropertyEdit fresh(layer, inspector, "root.position");
    REQUIRE(fresh.canWrite());
    CHECK(layer.transactionGeneration() != owner);
    CHECK_FALSE(blocked.canWrite());
    const auto before = layer.root().position;
    layer.root().position.x += 5;
    layer.markDirty();
    layer.commitUndoTransaction();
    REQUIRE(layer.undo());
    CHECK(layer.root().position == before);
}

TEST_CASE("Scene deactivation commits the inspector edit only while it owns the transaction")
{
    editor::LayerDocument layer;
    editor::SceneContentEditor content;
    const editor::DocumentId id{18};
    auto& inspector = content.sessionFor(id).inspector;
    const auto original = layer.root().name;
    REQUIRE(layer.beginUndoTransaction());
    inspector.activeEditKey = "root.name";
    inspector.transactionGeneration = layer.transactionGeneration();
    layer.root().name = "Inspector";
    layer.markDirty();

    SUBCASE("active inspector edit commits on deactivation")
    {
        content.deactivate(id, layer, {});
        CHECK(inspector.activeEditKey.empty());
        REQUIRE_FALSE(layer.hasActiveUndoTransaction());
        CHECK(layer.root().name == "Inspector");
        REQUIRE(layer.undo());
        CHECK(layer.root().name == original);
    }

    SUBCASE("undo leaves a stale inspector key before a replacement edit starts")
    {
        REQUIRE(layer.undo());
        REQUIRE(layer.root().name == original);
        REQUIRE(inspector.activeEditKey == "root.name");
        REQUIRE(layer.beginUndoTransaction());
        const auto replacement = layer.transactionGeneration();
        REQUIRE(replacement != inspector.transactionGeneration);
        layer.root().name = "Replacement";
        layer.markDirty();

        content.deactivate(id, layer, {});
        CHECK(inspector.activeEditKey.empty());
        REQUIRE(layer.hasActiveUndoTransaction());
        REQUIRE(layer.transactionGeneration() == replacement);
        REQUIRE(layer.root().name == "Replacement");
        layer.commitUndoTransaction();
        REQUIRE_FALSE(layer.hasActiveUndoTransaction());
        CHECK(layer.root().name == "Replacement");
        REQUIRE(layer.undo());
        CHECK(layer.root().name == original);
        CHECK_FALSE(layer.canUndo());
    }
}

TEST_CASE("Scene deactivation finishes the owning keyboard move and leaves other sessions alone")
{
    editor::DocumentRegistry registry;
    auto& layer = static_cast<editor::LayerDocument&>(*registry.openOrActivate(std::make_unique<editor::LayerDocument>()));
    editor::SceneContentEditor content;
    auto& session = content.sessionFor(layer.documentId());
    session.keyboardMoveTransactionActive = layer.beginUndoTransaction();
    REQUIRE(session.keyboardMoveTransactionActive);
    session.keyboardMoveTransactionGeneration = layer.transactionGeneration();
    const auto before = layer.root().position;
    layer.root().position.x += 3;
    layer.markDirty();
    content.sessionFor(editor::DocumentId{99}).zoom = 2;
    content.deactivate(layer.documentId(), layer, {});
    CHECK_FALSE(layer.hasActiveUndoTransaction());
    CHECK_FALSE(session.keyboardMoveTransactionActive);
    REQUIRE(layer.undo());
    CHECK(layer.root().position == before);
    content.onDocumentClosed(layer.documentId());
    CHECK(content.sessionFor(editor::DocumentId{99}).zoom == 2);
}

TEST_CASE("Layer canvas gestures respect inspector ownership and stop on undo")
{
    enum class Scenario { HeldWithoutTransaction, HeldWithReplacement, FinishImmediately };
    const auto exercise = [](bool editShape, bool resize, Scenario scenario) {
        CAPTURE(editShape);
        CAPTURE(resize);
        CAPTURE(static_cast<int>(scenario));
        HeadlessSceneInput gui;
        editor::EditorContext context;
        editor::LayerDocument document;
        document.root().id = "root";
        auto& node = document.root().children.emplace_back();
        node.id = "child";
        node.position = {100, 100};
        node.size = {100, 100};
        document.addShape("Rectangle")->position = {100, 100};
        editor::NodeSelectCanvasTool nodeTool;
        editor::ShapeEditCanvasTool shapeTool;
        if (!editShape)
            REQUIRE(document.selectNode("child"));
        const auto canvas = editShape ? shapeCanvas() : nodeCanvas();
        const auto input = [&] {
            if (editShape)
                shapeTool.handleInput(context, document, canvas);
            else
                nodeTool.handleInput(context, document, canvas);
        };
        const auto position = [&] {
            return editShape ? document.shapes().front().position : document.root().children.front().position;
        };
        const auto size = [&] {
            return editShape ? document.shapes().front().size : document.root().children.front().size;
        };
        const auto before = position();
        const auto originalSize = size();
        const ImVec2 start = resize ? ImVec2(150, 150) : ImVec2(100, 100);
        gui.mousePosition(start);
        gui.frame(input);
        REQUIRE(document.beginUndoTransaction());
        document.root().name = "Inspector";
        const auto inspector = document.transactionGeneration();
        gui.leftButton(true);
        gui.frame(input);
        gui.mousePosition({180, 180});
        gui.frame(input);
        gui.leftButton(false);
        gui.frame(input);
        CHECK(position() == before);
        CHECK(size() == originalSize);
        REQUIRE(document.hasActiveUndoTransaction());
        REQUIRE(document.transactionGeneration() == inspector);
        document.commitUndoTransaction();

        gui.mousePosition(start);
        gui.frame(input);
        gui.leftButton(true);
        gui.frame(input);
        REQUIRE(document.hasActiveUndoTransaction());
        gui.mousePosition({180, 180});
        gui.frame(input);
        if (resize)
            REQUIRE(size() != originalSize);
        else
            REQUIRE(position() != before);
        REQUIRE(document.undo());
        REQUIRE_FALSE(document.root().children.empty());
        REQUIRE_FALSE(document.shapes().empty());
        REQUIRE(position() == before);
        REQUIRE(size() == originalSize);
        if (scenario == Scenario::HeldWithoutTransaction)
        {
            gui.mousePosition({200, 200});
            gui.frame(input);
            CHECK_FALSE(document.hasActiveUndoTransaction());
            CHECK(position() == before);
            CHECK(size() == originalSize);
        }
        REQUIRE(document.beginUndoTransaction());
        const auto newer = document.transactionGeneration();
        REQUIRE(document.root().name == "Inspector");
        document.root().name = "Replacement";
        document.markDirty();
        if (scenario != Scenario::FinishImmediately)
        {
            gui.mousePosition({220, 220});
            gui.frame(input);
        }
        else
        {
            if (editShape)
                shapeTool.cancel(document);
            else
                nodeTool.cancel(document);
        }
        gui.leftButton(false);
        gui.frame(input);
        CHECK(position() == before);
        CHECK(size() == originalSize);
        REQUIRE(document.hasActiveUndoTransaction());
        REQUIRE(document.transactionGeneration() == newer);
        document.commitUndoTransaction();
        REQUIRE(document.root().name == "Replacement");
        REQUIRE(document.undo());
        CHECK(document.root().name == "Inspector");
        CHECK(position() == before);
        CHECK(size() == originalSize);
    };
    for (auto scenario : {Scenario::HeldWithoutTransaction, Scenario::HeldWithReplacement, Scenario::FinishImmediately})
    {
        exercise(false, false, scenario);
        exercise(false, true, scenario);
        exercise(true, false, scenario);
        exercise(true, true, scenario);
    }
}

TEST_CASE("Undo blocks held arrow repeats until release and preserves newer transactions")
{
    HeadlessSceneInput gui;
    editor::EditorContext context;
    editor::LayerDocument layer;
    layer.root().id = "root";
    layer.root().children.emplace_back().id = "child";
    REQUIRE(layer.selectNode("child"));
    editor::SceneContentEditor content;
    const editor::DocumentId id{17};
    const auto input = [&] {
        ImGui::SetNextWindowFocus();
        ImGui::Begin("Scene");
        content.handleKeyboardInput(context, layer, id, {});
        ImGui::End();
    };
    gui.frame(input);
    auto& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiKey_RightArrow, true);
    gui.frame(input);
    REQUIRE(layer.selectedNode()->position.x == 1);
    REQUIRE(layer.undo());
    REQUIRE(layer.selectedNode() != nullptr);
    REQUIRE(layer.selectedNode()->position.x == 0);
    SUBCASE("another transaction starts before the next frame")
    {
        REQUIRE(layer.beginUndoTransaction());
        const auto newer = layer.transactionGeneration();
        gui.frame(input);
        content.deactivate(id, layer, {});
        CHECK(layer.hasActiveUndoTransaction());
        CHECK(layer.transactionGeneration() == newer);
        layer.commitUndoTransaction();
    }
    SUBCASE("no replacement transaction") {}
    io.DeltaTime = io.KeyRepeatDelay + 2 * io.KeyRepeatRate;
    gui.frame(input);
    gui.frame(input);
    CHECK_FALSE(content.sessionFor(id).keyboardMoveTransactionActive);
    CHECK_FALSE(layer.hasActiveUndoTransaction());
    CHECK(layer.selectedNode()->position.x == 0);
    io.AddKeyEvent(ImGuiKey_RightArrow, false);
    gui.frame(input);
    io.AddKeyEvent(ImGuiKey_RightArrow, true);
    gui.frame(input);
    CHECK(layer.selectedNode()->position.x == 1);
    content.deactivate(id, layer, {});
    CHECK_FALSE(layer.hasActiveUndoTransaction());
}

TEST_CASE("Layer editor closed-document notification releases the session and preserves global clipboard")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("close.layer");
    std::string message;
    REQUIRE_MESSAGE(editor::LayerDocument::createDefaultFile(path, message), message);

    editor::EditorContext context;
    auto candidate = std::make_unique<editor::LayerDocument>();
    REQUIRE_MESSAGE(candidate->open(path), candidate->lastError());
    auto* layer = static_cast<editor::LayerDocument*>(context.documents().openOrActivate(std::move(candidate)));
    REQUIRE(layer != nullptr);
    const editor::DocumentId id = layer->documentId();
    editor::SceneNode* node = layer->addChildNode("root");
    REQUIRE(node != nullptr);

    auto clipboard = std::make_shared<editor::SceneNodeClipboardService>();
    context.services().add(clipboard);
    REQUIRE(clipboard->copyNode(*layer, id, node->id));

    editor::LayerDocumentEditor documentEditor;
    documentEditor.update(context, *layer, 0.0f);
    documentEditor.onDeactivate(context);
    REQUIRE(documentEditor.hasSession(id));
    std::string closeMessage;
    REQUIRE(context.documents().closeDocument(0, closeMessage, true));
    CHECK(context.documents().findById(id) == nullptr);
    documentEditor.onDocumentClosed(context, id);
    CHECK_FALSE(documentEditor.hasSession(id));
    documentEditor.onDocumentClosed(context, id);
    CHECK_FALSE(documentEditor.hasSession(id));
    CHECK(clipboard->hasNode());
}
