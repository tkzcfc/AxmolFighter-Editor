#include "modules/ContentModule.h"

#include "core/EditorContext.h"
#include "core/ShortcutRouting.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "framework/documents/DocumentCloseService.h"
#include "framework/documents/IEditorDocument.h"
#include "framework/panels/PanelCatalog.h"
#include "imgui.h"
#include "imgui_internal.h"

#include <algorithm>
#include <unordered_map>
#include <vector>

namespace editor
{
ContentModule::ContentModule() : PanelModule(panel_id::Content) {}

void ContentModule::drawContent(EditorContext& context)
{
    drawDocumentTabs(context);
    if (!m_statusMessage.empty())
        ImGui::TextWrapped("%s", m_statusMessage.c_str());

    ImGui::Separator();
    drawActiveDocument(context);
}

void ContentModule::drawDocumentTabs(EditorContext& context)
{
    auto& documents = context.documents().documents();
    if (documents.empty())
    {
        m_lastTabActiveIndex = DocumentRegistry::npos;
        ImGui::TextDisabled("No document open.");
        return;
    }

    std::size_t pendingClose      = DocumentRegistry::npos;
    std::size_t selectedIndex     = context.documents().activeIndex();
    auto closeService             = context.services().get<DocumentCloseService>();
    const bool closePending       = closeService && closeService->hasRequest();
    const bool externalActivation = context.documents().activeRevision() != m_seenDocumentActiveRevision;
    const bool preserveActiveTab  = closePending || m_preserveActiveTabSelection;
    const bool forceSelectedTab = preserveActiveTab || externalActivation || selectedIndex != m_lastTabActiveIndex;
    m_preserveActiveTabSelection = closePending;
    enum class TabCommand
    {
        None,
        Close,
        CloseOthers,
        CloseLeft,
        CloseRight,
    };
    TabCommand pendingCommand = TabCommand::None;
    std::size_t commandTarget = DocumentRegistry::npos;
    std::unordered_map<ImGuiID, std::size_t> documentIndicesByTabId;
    std::vector<std::size_t> visualOrder;
    if (ImGui::BeginTabBar("DocumentTabs", ImGuiTabBarFlags_Reorderable))
    {
        for (std::size_t index = 0; index < documents.size(); ++index)
        {
            auto& document    = documents[index];
            std::string label = document->getDisplayName();
            if (document->isReadOnly())
                label += " [Read-only]";
            if (document->isDirty())
                label += "*";
            label += "###" + std::to_string(document->documentId().value);

            bool open = true;
            const ImGuiTabItemFlags tabFlags =
                forceSelectedTab && selectedIndex == index ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
            documentIndicesByTabId.emplace(ImGui::GetID(label.c_str()), index);
            if (ImGui::BeginTabItem(label.c_str(), &open, tabFlags))
            {
                if (!externalActivation && !preserveActiveTab)
                    selectedIndex = index;
                ImGui::EndTabItem();
            }

            if (!open)
                pendingClose = index;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", IEditorDocument::pathText(document->path()).c_str());

            ImGui::PushID(label.c_str());
            if (ImGui::BeginPopupContextItem("DocumentContextMenu"))
            {
                ShortcutRoutingFrame::capture();
                commandTarget = index;
                if (ImGui::MenuItem("Close"))
                    pendingCommand = TabCommand::Close;
                if (ImGui::MenuItem("Close Others"))
                    pendingCommand = TabCommand::CloseOthers;
                if (ImGui::MenuItem("Close Left"))
                    pendingCommand = TabCommand::CloseLeft;
                if (ImGui::MenuItem("Close Right"))
                    pendingCommand = TabCommand::CloseRight;
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }

        if (ImGuiTabBar* tabBar = ImGui::GetCurrentTabBar())
        {
            visualOrder.reserve(static_cast<std::size_t>(tabBar->Tabs.Size));
            for (int tabIndex = 0; tabIndex < tabBar->Tabs.Size; ++tabIndex)
            {
                const auto documentIndex = documentIndicesByTabId.find(tabBar->Tabs[tabIndex].ID);
                if (documentIndex != documentIndicesByTabId.end())
                    visualOrder.push_back(documentIndex->second);
            }
        }
        ImGui::EndTabBar();
    }

    if (pendingClose == DocumentRegistry::npos && !closePending && selectedIndex < documents.size() &&
        context.documents().setActiveIndex(selectedIndex))
    {
        m_lastTabActiveIndex         = selectedIndex;
        m_seenDocumentActiveRevision = context.documents().activeRevision();
    }

    if (pendingClose != DocumentRegistry::npos)
    {
        if (closeService)
        {
            closeService->request(context.documents(), DocumentIntent::Close, pendingClose);
            m_preserveActiveTabSelection = true;
        }
        else
            m_statusMessage = "Document close service is not available.";
    }

    if (pendingCommand == TabCommand::Close)
    {
        if (closeService)
        {
            context.documents().setActiveIndex(commandTarget);
            closeService->request(context.documents(), DocumentIntent::Close, commandTarget);
            m_preserveActiveTabSelection = true;
        }
        else
            m_statusMessage = "Document close service is not available.";
    }
    else if (pendingCommand != TabCommand::None)
    {
        const auto targetPosition = std::find(visualOrder.begin(), visualOrder.end(), commandTarget);
        if (targetPosition == visualOrder.end())
            return;

        context.documents().setActiveIndex(commandTarget);
        std::vector<std::size_t> closeIndices;
        for (auto position = visualOrder.begin(); position != visualOrder.end(); ++position)
        {
            const bool closeDocument = pendingCommand == TabCommand::CloseOthers ? *position != commandTarget :
                                       pendingCommand == TabCommand::CloseLeft ? position < targetPosition :
                                                                                 position > targetPosition;
            if (closeDocument)
                closeIndices.push_back(*position);
        }

        std::size_t dirtyCount = 0;
        const std::size_t closedCount = context.documents().closeCleanDocuments(closeIndices, dirtyCount);
        m_statusMessage = "Closed " + std::to_string(closedCount) + " clean document(s).";
        if (dirtyCount > 0)
            m_statusMessage += " " + std::to_string(dirtyCount) + " modified document(s) kept open.";
        m_lastTabActiveIndex = DocumentRegistry::npos;
    }

}

void ContentModule::drawActiveDocument(EditorContext& context)
{
    IEditorDocument* activeDocument = context.documents().activeDocument();
    auto registry = context.services().get<DocumentEditorRegistry>();
    IDocumentEditor* editor = registry ? registry->synchronizeActiveDocument(context, activeDocument) : nullptr;
    if (!activeDocument)
        return;

    if (editor)
    {
        const std::string documentScope = std::to_string(activeDocument->documentId().value);
        ImGui::PushID(documentScope.c_str());
        editor->drawContent(context, *activeDocument);
        ImGui::PopID();
        return;
    }

    ImGui::TextDisabled("This document type has no editor yet.");
}
}  // namespace editor
