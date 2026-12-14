#pragma once

#include "document_editors/IDocumentEditor.h"
#include "scene/SceneContentEditor.h"

namespace editor
{
class LayerDocument;

class LayerDocumentEditor final : public IDocumentEditor
{
public:
    std::type_index documentType() const override;
    void update(EditorContext& context, IEditorDocument& document, float deltaTime) override;
    void drawContent(EditorContext& context, IEditorDocument& document) override;
    void drawInspector(EditorContext& context, IEditorDocument& document) override;
    void onDeactivate(EditorContext& context) override;
    void onDocumentClosed(EditorContext& context, DocumentId documentId) override;
    bool hasSession(DocumentId id) const { return m_sceneContentEditor.hasSession(id); }

private:
    SceneContentSessionState& activateDocument(EditorContext& context, LayerDocument& document);
    void discardDocument(DocumentId id);

    SceneContentEditor m_sceneContentEditor;
    DocumentId m_activeDocumentId;
};
}  // namespace editor
