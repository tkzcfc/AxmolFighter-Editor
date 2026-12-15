#include "modules/InspectorModule.h"

#include "core/EditorContext.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "document_editors/IDocumentEditor.h"
#include "framework/panels/PanelCatalog.h"
#include "imgui.h"

#include <string>

namespace editor
{
InspectorModule::InspectorModule() : PanelModule(panel_id::Inspector) {}

void InspectorModule::drawContent(EditorContext& context)
{
    IEditorDocument* document = context.documents().activeDocument();
    auto registry = context.services().get<DocumentEditorRegistry>();
    IDocumentEditor* editor = registry ? registry->synchronizeActiveDocument(context, document) : nullptr;
    if (!document)
    {
        ImGui::TextDisabled("No selection.");
        return;
    }

    if (editor)
    {
        const std::string documentScope = std::to_string(document->documentId().value);
        ImGui::PushID(documentScope.c_str());
        ImGui::BeginDisabled(document->isReadOnly());
        editor->drawInspector(context, *document);
        ImGui::EndDisabled();
        ImGui::PopID();
        return;
    }

    drawDocumentInfoInspector(*document);
}
}  // namespace editor
