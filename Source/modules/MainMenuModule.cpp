#include "modules/MainMenuModule.h"

#include "axmol.h"
#include "core/EditorContext.h"
#include "core/EditorPreferencesService.h"
#include "core/LayoutService.h"
#include "core/ShortcutRouting.h"
#include "framework/documents/DocumentCloseService.h"
#include "framework/documents/IEditorDocument.h"
#include "framework/panels/PanelCatalog.h"
#include "imgui.h"
#include "modules/PanelVisibilityService.h"

namespace editor
{
namespace
{
void drawPanelMenuItems(EditorContext& context, PanelMenu menu)
{
    const auto catalog = context.services().get<PanelCatalog>();
    const auto visibility = context.services().get<PanelVisibilityService>();
    for (const PanelDescriptor& panel : catalog->panels())
    {
        if (panel.menu != menu)
            continue;

        if (menu == PanelMenu::File)
        {
            if (ImGui::MenuItem(panel.title.c_str()) && visibility)
                visibility->open(panel.panelId);
            continue;
        }

        const bool open = !panel.toggleable || (visibility && visibility->isOpen(panel.panelId));
        if (ImGui::MenuItem(panel.title.c_str(), nullptr, open, panel.toggleable) && visibility)
            visibility->setOpen(panel.panelId, !open);
    }
}
}  // namespace

void MainMenuModule::onAttach(EditorContext&) {}

void MainMenuModule::onDetach(EditorContext&) {}

void MainMenuModule::onUpdate(EditorContext&, float) {}

void MainMenuModule::onAfterImGuiRender(EditorContext& context)
{
    if (!canRouteGlobalShortcut())
        return;

    ImGuiIO& io = ImGui::GetIO();
    if (!io.KeyCtrl || io.KeyAlt || io.KeySuper)
        return;

    if (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_S, false))
    {
        saveAllDocuments(context);
    }
    else if (auto* active = context.documents().activeDocument(); active && active->isReadOnly())
        return;
    else if (ImGui::IsKeyPressed(ImGuiKey_Z, false))
    {
        if (io.KeyShift)
            redoActiveDocument(context);
        else
            undoActiveDocument(context);
    }
    else if (!io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Y, false))
    {
        redoActiveDocument(context);
    }
    else if (ImGui::IsKeyPressed(ImGuiKey_S, false))
    {
        saveActiveDocument(context);
    }
}

void MainMenuModule::onImGuiRender(EditorContext& context)
{
    if (!ImGui::BeginMainMenuBar())
        return;

    if (ImGui::BeginMenu("File"))
    {
        ShortcutRoutingFrame::capture();
        const auto* active = context.documents().activeDocument();
        if (ImGui::MenuItem("Save", "Ctrl+S", false, active && !active->isReadOnly()))
            saveActiveDocument(context);
        if (ImGui::MenuItem("Save All", "Ctrl+Shift+S"))
            saveAllDocuments(context);
        if (ImGui::MenuItem("Reload"))
            reloadActiveDocument(context);
        if (ImGui::MenuItem("Close"))
            closeActiveDocument(context);
        if (ImGui::MenuItem("Close All"))
            closeAllCleanDocuments(context);
        ImGui::Separator();
        drawPanelMenuItems(context, PanelMenu::File);
        ImGui::Separator();
        if (ImGui::MenuItem("Exit"))
        {
            if (auto closeService = context.services().get<DocumentCloseService>())
                closeService->request(context.documents(), DocumentIntent::Exit, DocumentRegistry::npos,
                                      [] { ax::Director::getInstance()->end(); });
            else
                m_statusMessage = "Document close service is not available.";
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Edit"))
    {
        ShortcutRoutingFrame::capture();
        IEditorDocument* document = context.documents().activeDocument();
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, document && document->canUndo()))
            undoActiveDocument(context);
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, document && document->canRedo()))
            redoActiveDocument(context);
        if (auto preferences = context.services().get<EditorPreferencesService>())
        {
            bool showRootBounds = preferences->showRootBounds();
            if (ImGui::MenuItem("Show Root Bounds", nullptr, showRootBounds))
                preferences->setShowRootBounds(!showRootBounds);
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Window"))
    {
        ShortcutRoutingFrame::capture();
        if (ImGui::MenuItem("Reset Layout"))
        {
            if (auto layoutService = context.services().get<LayoutService>())
                layoutService->requestResetLayout();
        }
        ImGui::Separator();
        drawPanelMenuItems(context, PanelMenu::Window);
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Tools"))
    {
        ShortcutRoutingFrame::capture();
        drawPanelMenuItems(context, PanelMenu::Tools);
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help"))
    {
        ShortcutRoutingFrame::capture();
        ImGui::TextDisabled("Axmol Editor");
        ImGui::EndMenu();
    }

    if (!m_statusMessage.empty())
    {
        ImGui::Separator();
        ImGui::TextUnformatted(m_statusMessage.c_str());
    }

    ImGui::EndMainMenuBar();
}

void MainMenuModule::saveActiveDocument(EditorContext& context)
{
    IEditorDocument* document = context.documents().activeDocument();
    if (!document)
    {
        m_statusMessage = "No active document.";
        return;
    }

    if (document->save())
        m_statusMessage = "Saved " + document->getDisplayName();
    else
        m_statusMessage = "Save failed: " + document->lastError();
}

void MainMenuModule::saveAllDocuments(EditorContext& context)
{
    std::string message;
    std::size_t savedCount = 0;
    if (context.documents().saveAll(message, savedCount))
        m_statusMessage =
            savedCount == 0 ? "No dirty documents." : "Saved " + std::to_string(savedCount) + " document(s).";
    else
        m_statusMessage = message;
}

void MainMenuModule::undoActiveDocument(EditorContext& context)
{
    IEditorDocument* document = context.documents().activeDocument();
    if (!document)
    {
        m_statusMessage = "No active document.";
        return;
    }

    if (document->undo())
        m_statusMessage = "Undid " + document->getDisplayName();
    else
        m_statusMessage = "Nothing to undo.";
}

void MainMenuModule::redoActiveDocument(EditorContext& context)
{
    IEditorDocument* document = context.documents().activeDocument();
    if (!document)
    {
        m_statusMessage = "No active document.";
        return;
    }

    if (document->redo())
        m_statusMessage = "Redid " + document->getDisplayName();
    else
        m_statusMessage = "Nothing to redo.";
}

void MainMenuModule::reloadActiveDocument(EditorContext& context)
{
    IEditorDocument* document = context.documents().activeDocument();
    if (!document)
    {
        m_statusMessage = "No active document.";
        return;
    }
    if (document->path().empty())
    {
        m_statusMessage = "Document path is empty.";
        return;
    }

    auto closeService = context.services().get<DocumentCloseService>();
    if (!closeService)
    {
        m_statusMessage = "Document close service is not available.";
        return;
    }

    auto& documents = context.documents();
    closeService->request(documents, DocumentIntent::Reload, documents.activeIndex());
    m_statusMessage.clear();
    if (!closeService->needsConfirmation(documents) && closeService->resolve(documents, UnsavedChoice::Save))
        m_statusMessage = "Reloaded " + document->getDisplayName();
}

void MainMenuModule::closeActiveDocument(EditorContext& context)
{
    if (!context.documents().activeDocument())
    {
        m_statusMessage = "No active document.";
        return;
    }

    if (auto closeService = context.services().get<DocumentCloseService>())
        closeService->request(context.documents(), DocumentIntent::Close, context.documents().activeIndex());
    else
        m_statusMessage = "Document close service is not available.";
}

void MainMenuModule::closeAllCleanDocuments(EditorContext& context)
{
    std::size_t dirtyCount        = 0;
    const std::size_t closedCount = context.documents().closeCleanDocuments(dirtyCount);
    m_statusMessage               = "Closed " + std::to_string(closedCount) + " clean document(s).";
    if (dirtyCount > 0)
        m_statusMessage += " " + std::to_string(dirtyCount) + " dirty document(s) kept open.";
}
}  // namespace editor
