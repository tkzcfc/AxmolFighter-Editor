#include "document_editors/FrameAnimationDocumentEditor.h"

#include "documents/AniDocument.h"
#include "imgui.h"

namespace editor
{
namespace
{
constexpr const char* kAnimationTimelinePanelId = "Animation Timeline";
}

std::type_index FrameAnimationDocumentEditor::documentType() const
{
    return typeid(AniDocument);
}

void FrameAnimationDocumentEditor::update(EditorContext& context, IEditorDocument& document, float deltaTime)
{
    auto& aniDocument = static_cast<AniDocument&>(document);
    m_editor.update(context, aniDocument, deltaTime);
}

void FrameAnimationDocumentEditor::drawContent(EditorContext& context, IEditorDocument& document)
{
    m_editor.drawContent(context, static_cast<AniDocument&>(document));
}

void FrameAnimationDocumentEditor::drawInspector(EditorContext& context, IEditorDocument& document)
{
    m_editor.drawInspector(context, static_cast<AniDocument&>(document));
}

void FrameAnimationDocumentEditor::onDeactivate(EditorContext& context)
{
    m_editor.deactivate(context);
}

void FrameAnimationDocumentEditor::onDocumentClosed(EditorContext&, DocumentId id)
{
    m_editor.onDocumentClosed(id);
}

const std::vector<DocumentBottomPanelDescriptor>& FrameAnimationDocumentEditor::bottomPanels() const
{
    static const std::vector<DocumentBottomPanelDescriptor> kPanels = {
        {kAnimationTimelinePanelId, kAnimationTimelinePanelId, true}};
    return kPanels;
}

void FrameAnimationDocumentEditor::drawBottomPanel(EditorContext& context,
                                                    IEditorDocument& document,
                                                    std::string_view panelId)
{
    if (panelId == kAnimationTimelinePanelId)
    {
        ImGui::BeginDisabled(document.isReadOnly());
        m_editor.drawTimeline(context, static_cast<AniDocument&>(document));
        ImGui::EndDisabled();
    }
    else
        m_editor.prepare(context, static_cast<AniDocument&>(document));
}
}  // namespace editor
