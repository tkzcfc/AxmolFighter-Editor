#include "modules/DockingLayoutModule.h"

#include "core/EditorContext.h"
#include "core/LayoutService.h"
#include "framework/panels/PanelCatalog.h"
#include "imgui_internal.h"

namespace editor
{
void DockingLayoutModule::onAttach(EditorContext&) {}

void DockingLayoutModule::onDetach(EditorContext&) {}

void DockingLayoutModule::onUpdate(EditorContext&, float) {}

void DockingLayoutModule::onImGuiRender(EditorContext& context)
{
    const ImGuiID dockSpaceId = m_dockSpace.draw();
    if (shouldBuildLayout(context))
    {
        buildDefaultLayout(context, dockSpaceId);
        m_layoutInitialized = true;
    }
}

void DockingLayoutModule::buildDefaultLayout(EditorContext& context, ImGuiID dockSpaceId)
{
    ImGuiViewport* viewport = ImGui::GetMainViewport();

    ImGui::DockBuilderRemoveNode(dockSpaceId);
    ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodePos(dockSpaceId, viewport->WorkPos);
    ImGui::DockBuilderSetNodeSize(dockSpaceId, viewport->WorkSize);

    ImGuiID centerNode = dockSpaceId;
    ImGuiID leftNode = 0;
    ImGuiID assetPreviewNode = 0;
    ImGuiID rightNode = 0;
    ImGuiID bottomNode = 0;

    ImGui::DockBuilderSplitNode(centerNode, ImGuiDir_Left, 0.22f, &leftNode, &centerNode);
    ImGui::DockBuilderSplitNode(centerNode, ImGuiDir_Right, 0.25f, &rightNode, &centerNode);
    ImGui::DockBuilderSplitNode(centerNode, ImGuiDir_Down, 0.28f, &bottomNode, &centerNode);
    ImGui::DockBuilderSplitNode(leftNode, ImGuiDir_Down, 0.35f, &assetPreviewNode, &leftNode);

    const auto catalog = context.services().get<PanelCatalog>();
    for (const std::string& panelId : catalog->dockOrder())
    {
        const PanelDescriptor& panel = catalog->at(panelId);
        switch (panel.dock)
        {
        case PanelDock::None:
            break;
        case PanelDock::Left:
            ImGui::DockBuilderDockWindow(panel.title.c_str(), leftNode);
            break;
        case PanelDock::AssetPreview:
            ImGui::DockBuilderDockWindow(panel.title.c_str(), assetPreviewNode);
            break;
        case PanelDock::Bottom:
            ImGui::DockBuilderDockWindow(panel.title.c_str(), bottomNode);
            break;
        case PanelDock::Center:
            ImGui::DockBuilderDockWindow(panel.title.c_str(), centerNode);
            break;
        case PanelDock::Right:
            ImGui::DockBuilderDockWindow(panel.title.c_str(), rightNode);
            break;
        }
    }

    ImGui::DockBuilderFinish(dockSpaceId);
}

bool DockingLayoutModule::shouldBuildLayout(EditorContext& context) const
{
    const auto layoutService = context.services().get<LayoutService>();
    const bool resetRequested = layoutService && layoutService->consumeResetLayoutRequest();
    return !m_layoutInitialized || resetRequested;
}
}  // namespace editor
