#pragma once

#include "features/combat/session/BoxCanvasDrag.h"
#include "features/combat/ui/BoxInspector.h"
#include "framework/documents/IEditorDocument.h"
#include "scene/canvas/SceneCanvas.h"

#include <map>

namespace editor
{
class BoxDocument;
class BoxEditorSessionService;
class DocumentRegistry;
struct CombatBox;
class EditorContext;

class BoxEditor
{
public:
    void drawContent(EditorContext& context, BoxDocument& document);
    void drawInspector(EditorContext& context, BoxDocument& document);
    void activateDocument(EditorContext& context, BoxDocument& document);
    void beginFrame(DocumentRegistry& registry);
    void reset(DocumentRegistry& registry);
    void discardDocument(DocumentRegistry& registry, DocumentId id);

private:
    struct DocumentIdLess
    {
        bool operator()(DocumentId left, DocumentId right) const { return left.value < right.value; }
    };

    void drawCanvas(DocumentRegistry& registry, BoxEditorSessionService& session, BoxDocument& document, float height);
    void handleCanvasDrag(const BoxEditorSessionService& session,
                          DocumentRegistry& registry,
                          BoxDocument& document,
                          const SceneCanvasFrame& canvas,
                          bool hovered,
                          const CombatBox* editableBox);

    SceneCanvasViewState m_viewState;
    DocumentId m_documentId;
    std::size_t m_loadGeneration = 0;
    std::map<DocumentId, SceneCanvasViewState, DocumentIdLess> m_viewStates;
    BoxInspector m_inspector;
    BoxCanvasDrag m_drag;
    bool m_canvasDrawn = false;
    bool m_inspectorDrawn = false;
};
}  // namespace editor
