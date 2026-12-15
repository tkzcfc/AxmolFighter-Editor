#include "document_editors/IDocumentEditor.h"

#include "framework/documents/IEditorDocument.h"
#include "imgui.h"

namespace editor
{
void drawDocumentInfoInspector(const IEditorDocument& document)
{
    ImGui::Text("Document");
    ImGui::Separator();
    ImGui::Text("Name: %s", document.getDisplayName().c_str());
    ImGui::TextWrapped("Path: %s", IEditorDocument::pathText(document.path()).c_str());
    ImGui::Text("Dirty: %s", document.isDirty() ? "Yes" : "No");
}

const std::vector<DocumentBottomPanelDescriptor>& IDocumentEditor::bottomPanels() const
{
    static const std::vector<DocumentBottomPanelDescriptor> kNoPanels;
    return kNoPanels;
}
}  // namespace editor
