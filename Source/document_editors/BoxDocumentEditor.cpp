#include "document_editors/BoxDocumentEditor.h"

#include "features/combat/session/BoxEditorSessionService.h"
#include "core/EditorContext.h"
#include "documents/BoxDocument.h"
#include "imgui.h"

#include <string>

namespace editor
{
namespace
{
constexpr const char* kBoxTimelinePanelId = "Box Timeline";

void pushBoxId(const IEditorDocument& document)
{
    const auto& box = static_cast<const BoxDocument&>(document);
    const auto key = std::to_string(box.documentId().value) + "/" + std::to_string(box.loadGeneration());
    ImGui::PushID(key.c_str());
}
}

std::type_index BoxDocumentEditor::documentType() const
{
    return typeid(BoxDocument);
}

BoxDocument& BoxDocumentEditor::activate(EditorContext& context, IEditorDocument& document)
{
    auto& boxDocument = static_cast<BoxDocument&>(document);
    m_editor.activateDocument(context, boxDocument);
    m_timeline.onDocumentChanged(boxDocument.documentId(), context.documents());
    if (auto session = context.services().get<BoxEditorSessionService>())
        session->bind(context.documents(), boxDocument, context.settings());
    return boxDocument;
}

void BoxDocumentEditor::update(EditorContext& context, IEditorDocument& document, float deltaTime)
{
    activate(context, document);
    m_editor.beginFrame(context.documents());
    if (!m_timelineDrawn)
        m_timeline.cancelDrag(context.documents());
    m_timelineDrawn = false;
    if (auto session = context.services().get<BoxEditorSessionService>())
        session->update(deltaTime);
}

void BoxDocumentEditor::drawContent(EditorContext& context, IEditorDocument& document)
{
    pushBoxId(document);
    m_editor.drawContent(context, activate(context, document));
    ImGui::PopID();
}

void BoxDocumentEditor::drawInspector(EditorContext& context, IEditorDocument& document)
{
    pushBoxId(document);
    m_editor.drawInspector(context, activate(context, document));
    ImGui::PopID();
}

void BoxDocumentEditor::onDeactivate(EditorContext& context)
{
    m_editor.reset(context.documents());
    m_timeline.onDocumentChanged({}, context.documents());
    if (auto session = context.services().get<BoxEditorSessionService>())
        session->clear();
}

void BoxDocumentEditor::onDocumentClosed(EditorContext& context, DocumentId id)
{
    m_editor.discardDocument(context.documents(), id);
    m_timeline.discardDocument(context.documents(), id);
    if (auto session = context.services().get<BoxEditorSessionService>())
        session->discardDocument(id);
}

const std::vector<DocumentBottomPanelDescriptor>& BoxDocumentEditor::bottomPanels() const
{
    static const std::vector<DocumentBottomPanelDescriptor> kPanels = {
        {kBoxTimelinePanelId, kBoxTimelinePanelId, true}};
    return kPanels;
}

void BoxDocumentEditor::drawBottomPanel(EditorContext& context,
                                        IEditorDocument& document,
                                        std::string_view panelId)
{
    if (panelId == kBoxTimelinePanelId)
    {
        m_timelineDrawn = true;
        pushBoxId(document);
        m_timeline.draw(context, activate(context, document));
        ImGui::PopID();
    }
}
}  // namespace editor
