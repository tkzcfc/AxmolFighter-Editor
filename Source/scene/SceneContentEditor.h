#pragma once

#include "framework/documents/IEditorDocument.h"
#include "scene/SceneDocument.h"
#include "scene/canvas/NodeSelectCanvasTool.h"
#include "scene/canvas/SceneCanvas.h"
#include "scene/canvas/SceneCanvasToolbarContext.h"
#include "scene/inspector/SceneNodeInspectorState.h"
#include "scene/runtime/ScenePreviewRuntime.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace editor
{
class EditorContext;

bool consumeSceneDeletePress();

struct SceneContentExtensionHooks
{
    std::function<void(EditorContext&, SceneDocument&, SceneCanvasToolbarContext&)> drawToolbar;
    std::function<bool(EditorContext&, SceneDocument&, const SceneCanvasContext&)> handleCanvasInteraction;
    std::function<void(EditorContext&, SceneDocument&, const SceneCanvasContext&)> drawCanvasOverlay;
    std::function<bool(SceneDocument&)> deleteSelection;
    std::function<bool(SceneDocument&, const SceneVec2&)> moveSelection;
    std::function<void(SceneDocument&)> cancelActiveInteraction;
};

struct SceneContentSessionState
{
    std::string activeToolId = "node.select";
    float zoom = 1.0f;
    ImVec2 pan;
    ScenePreviewRuntime previewRuntime;
    NodeSelectCanvasTool nodeSelectTool;
    bool keyboardMoveTransactionActive = false;
    std::uint64_t keyboardMoveTransactionGeneration = 0;
    bool blockHeldKeys = true;
    // A gesture invalidated by focus or history must wait for a new mouse press.
    bool blockHeldCanvasGesture = true;
    std::uint64_t canvasGestureTransactionGeneration = 0;
    std::uint64_t loadRevision = 0;
    SceneNodeInspectorState inspector;
    bool leftPan = false;
    bool middlePan = false;

    void resetForReload(std::uint64_t revision)
    {
        loadRevision = revision;
        previewRuntime.reset();
        nodeSelectTool.reset();
        keyboardMoveTransactionActive = false;
        keyboardMoveTransactionGeneration = 0;
        inspector = {};
        leftPan = middlePan = false;
        blockHeldKeys = true;
        blockHeldCanvasGesture = true;
        canvasGestureTransactionGeneration = 0;
    }
};

class SceneContentSessionStore final
{
public:
    SceneContentSessionState& forDocument(DocumentId id);
    bool contains(DocumentId id) const;
    void erase(DocumentId id);
    std::vector<DocumentId> documentIds() const;

private:
    std::unordered_map<std::uint64_t, std::unique_ptr<SceneContentSessionState>> m_sessions;
};

class SceneContentEditor final
{
public:
    SceneContentSessionState& sessionFor(DocumentId documentId) { return m_sessions.forDocument(documentId); }
    void deactivate(DocumentId documentId,
                    SceneDocument& document,
                    const SceneContentExtensionHooks& extensionHooks);
    void onDocumentClosed(DocumentId documentId);
    bool hasSession(DocumentId documentId) const { return m_sessions.contains(documentId); }
    std::vector<DocumentId> documentIds() const;
    void handleKeyboardInput(EditorContext& context,
                             SceneDocument& document,
                             DocumentId documentId,
                             const SceneContentExtensionHooks& extensionHooks);
    SceneCanvasContext handleCanvasInput(EditorContext& context,
                                         SceneDocument& document,
                                         DocumentId documentId,
                                         SceneCanvasFrame& frame,
                                         const SceneContentExtensionHooks& extensionHooks);
    void draw(EditorContext& context,
              SceneDocument& document,
              DocumentId documentId,
              std::uint64_t previewRevision,
              const std::string& displayName,
              const SceneContentExtensionHooks& extensionHooks);

private:
    void drawLeftToolbar(EditorContext& context,
                         SceneDocument& document,
                         SceneContentSessionState& session,
                         const SceneContentExtensionHooks& extensionHooks,
                         float height);
    void drawAlignmentToolbar(SceneDocument& document, SceneContentSessionState& session);
    void commitKeyboardMoveTransaction(SceneDocument& document, SceneContentSessionState& session);
    void handleNodeClipboardShortcuts(EditorContext& context,
                                      SceneDocument& document,
                                      DocumentId documentId,
                                      SceneContentSessionState& session);

    SceneContentSessionStore m_sessions;
};
}  // namespace editor
