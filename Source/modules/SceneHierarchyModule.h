#pragma once

#include "modules/PanelModule.h"
#include "framework/documents/IEditorDocument.h"
#include "scene/SceneDocument.h"
#include "scene/SceneTypes.h"

#include <string>

namespace editor
{
class SceneHierarchyModule : public PanelModule
{
public:
    SceneHierarchyModule();

private:
    void handleKeyboardInput(EditorContext& context, SceneDocument& document, DocumentId documentId);
    void drawContent(EditorContext& context) override;
    void drawSceneDocument(EditorContext& context, SceneDocument& document, DocumentId documentId);
    void drawSceneNode(EditorContext& context,
                       SceneDocument& document,
                       DocumentId documentId,
                       SceneNode& node,
                       bool isRoot,
                       bool editable,
                       std::string& pendingDeleteNodeId,
                       std::string& pendingReparentNodeId,
                       std::string& pendingReparentParentId,
                       std::string& pendingMoveNodeId,
                       SceneNodeSiblingMove& pendingMove,
                       std::string& pendingPasteParentId);
};
}  // namespace editor
