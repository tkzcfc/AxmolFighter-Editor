#pragma once

#include "features/combat/session/BoxCanvasDrag.h"
#include "features/combat/ui/BoxInspector.h"
#include "scene/canvas/SceneCanvas.h"

#include <string>

namespace editor
{
class BoxDocument;
class BoxEditorSessionService;
struct CombatBox;
class EditorContext;

class BoxEditor
{
public:
    void drawContent(EditorContext& context, BoxDocument& document);
    void drawInspector(EditorContext& context, BoxDocument& document);
    void reset();

private:
    void drawCanvas(BoxEditorSessionService& session, BoxDocument& document, float height);
    void handleCanvasDrag(const BoxEditorSessionService& session,
                          BoxDocument& document,
                          const SceneCanvasFrame& canvas,
                          bool hovered,
                          const CombatBox* editableBox);

    SceneCanvasViewState m_viewState;
    std::string m_documentPath;
    BoxInspector m_inspector;
    BoxCanvasDrag m_drag;
};
}  // namespace editor
