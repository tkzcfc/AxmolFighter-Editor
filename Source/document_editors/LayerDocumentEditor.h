#pragma once

#include "document_editors/IDocumentEditor.h"
#include "scene/SceneContentEditor.h"

namespace editor
{
class LayerDocumentEditor final : public IDocumentEditor
{
public:
    std::type_index documentType() const override;
    void update(EditorContext& context, IEditorDocument& document, float deltaTime) override;
    void drawContent(EditorContext& context, IEditorDocument& document) override;
    void drawInspector(EditorContext& context, IEditorDocument& document) override;
    void onDeactivate(EditorContext& context) override;

private:
    SceneContentEditor m_sceneContentEditor;
    std::string m_activeSceneEditKey;
};
}  // namespace editor
