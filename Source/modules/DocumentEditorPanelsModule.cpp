#include "modules/DocumentEditorPanelsModule.h"

#include "core/EditorContext.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "framework/documents/IEditorDocument.h"
#include "imgui.h"
#include "modules/PanelVisibilityService.h"

#include <string>

namespace editor
{
void DocumentEditorPanelsModule::onAttach(EditorContext&) {}

void DocumentEditorPanelsModule::onDetach(EditorContext& context)
{
    if (const auto registry = context.services().get<DocumentEditorRegistry>())
        registry->synchronizeActiveDocument(context, nullptr);
}

void DocumentEditorPanelsModule::onUpdate(EditorContext& context, float deltaTime)
{
    const auto registry = context.services().get<DocumentEditorRegistry>();
    IEditorDocument* document = context.documents().activeDocument();
    IDocumentEditor* editor = registry ? registry->synchronizeActiveDocument(context, document) : nullptr;
    if (editor && document)
        editor->update(context, *document, deltaTime);
}

void DocumentEditorPanelsModule::onImGuiRender(EditorContext& context)
{
    const auto registry = context.services().get<DocumentEditorRegistry>();
    const auto visibility = context.services().get<PanelVisibilityService>();
    if (!registry)
        return;

    IEditorDocument* document = context.documents().activeDocument();
    IDocumentEditor* activeEditor = registry->synchronizeActiveDocument(context, document);
    for (const DocumentBottomPanelDescriptor& panel : registry->bottomPanels())
    {
        if (visibility && !visibility->isOpen(panel.panelId))
            continue;
        bool open = true;
        if (!ImGui::Begin(panel.title.c_str(), &open))
        {
            ImGui::End();
            if (!open && visibility)
                visibility->close(panel.panelId);
            continue;
        }
        IDocumentEditor* owner = registry->findPanelOwner(panel.panelId);
        if (document && owner && owner == activeEditor)
        {
            const std::string documentScope = std::to_string(document->documentId().value);
            ImGui::PushID(documentScope.c_str());
            owner->drawBottomPanel(context, *document, panel.panelId);
            ImGui::PopID();
        }
        else
            ImGui::TextDisabled("Open the matching document type to edit this panel.");
        ImGui::End();
        if (!open && visibility)
            visibility->close(panel.panelId);
    }
}
}  // namespace editor
