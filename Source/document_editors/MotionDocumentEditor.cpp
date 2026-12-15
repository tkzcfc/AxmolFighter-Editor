#include "document_editors/MotionDocumentEditor.h"

#include "documents/MotionDocument.h"
#include "imgui.h"

namespace editor
{
std::type_index MotionDocumentEditor::documentType() const
{
    return typeid(MotionDocument);
}

void MotionDocumentEditor::update(EditorContext& context, IEditorDocument& document, float deltaTime)
{
    m_editor.update(context, static_cast<MotionDocument&>(document), deltaTime);
}

void MotionDocumentEditor::drawContent(EditorContext& context, IEditorDocument& document)
{
    ImGui::BeginDisabled(document.isReadOnly());
    m_editor.drawContent(context, static_cast<MotionDocument&>(document));
    ImGui::EndDisabled();
}

void MotionDocumentEditor::drawInspector(EditorContext& context, IEditorDocument& document)
{
    m_editor.drawInspector(context, static_cast<MotionDocument&>(document));
}

void MotionDocumentEditor::onDeactivate(EditorContext& context)
{
    m_editor.deactivate(context);
}

void MotionDocumentEditor::onDocumentClosed(EditorContext&, DocumentId id)
{
    m_editor.onDocumentClosed(id);
}

void MotionDocumentEditor::drawBottomPanel(EditorContext& context, IEditorDocument& document, std::string_view)
{
    m_editor.update(context, static_cast<MotionDocument&>(document), 0.0f);
}
}  // namespace editor
