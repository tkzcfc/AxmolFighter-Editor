#include "modules/InspectorModule.h"

#include "core/EditorContext.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "document_editors/IDocumentEditor.h"
#include "framework/panels/PanelCatalog.h"
#include "imgui.h"

namespace editor
{
InspectorModule::InspectorModule() : PanelModule(panel_id::Inspector) {}

void InspectorModule::drawContent(EditorContext& context)
{
    IEditorDocument* document = context.documents().activeDocument();
    if (!document)
    {
        ImGui::TextDisabled("No selection.");
        return;
    }

    if (auto registry = context.services().get<DocumentEditorRegistry>())
    {
        if (IDocumentEditor* editor = registry->find(*document))
        {
            editor->drawInspector(context, *document);
            return;
        }
    }

    drawDocumentInfoInspector(*document);
}
}  // namespace editor
