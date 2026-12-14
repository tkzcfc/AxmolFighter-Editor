#include "app/BuiltinPanels.h"

#include "document_editors/DocumentEditorRegistry.h"
#include "framework/panels/PanelCatalog.h"

#include <utility>

namespace editor
{
std::shared_ptr<PanelCatalog> makeBuiltinPanels(const DocumentEditorRegistry& registry)
{
    std::vector<PanelDescriptor> panels;
    const auto addFixed = [&](const char* id, PanelDock dock, PanelMenu menu, bool toggleable, bool openByDefault) {
        panels.push_back({id, id, dock, menu, toggleable, openByDefault});
    };

    addFixed(panel_id::EditorSettings, PanelDock::None, PanelMenu::File, false, false);
    addFixed(panel_id::Content, PanelDock::Center, PanelMenu::Window, false, true);
    addFixed(panel_id::SceneHierarchy, PanelDock::Bottom, PanelMenu::Window, false, true);
    addFixed(panel_id::Inspector, PanelDock::Right, PanelMenu::Window, false, true);
    addFixed(panel_id::Assets, PanelDock::Left, PanelMenu::Window, false, true);
    addFixed(panel_id::ShapeList, PanelDock::Bottom, PanelMenu::Window, false, true);
    addFixed(panel_id::Log, PanelDock::Bottom, PanelMenu::Window, true, true);

    std::vector<std::string> dockOrder{panel_id::Assets, panel_id::AssetPreview, panel_id::ShapeList, panel_id::Log};
    for (const auto& panel : registry.bottomPanels())
    {
        panels.push_back({panel.panelId, panel.title, PanelDock::Bottom, PanelMenu::Window, true, panel.openByDefault});
        dockOrder.push_back(panel.panelId);
    }
    dockOrder.insert(dockOrder.end(), {panel_id::SceneHierarchy, panel_id::Content, panel_id::Inspector});

    addFixed(panel_id::NpkExporter, PanelDock::None, PanelMenu::Tools, true, false);
    addFixed(panel_id::AssetPreview, PanelDock::AssetPreview, PanelMenu::None, false, true);
    return std::make_shared<PanelCatalog>(std::move(panels), std::move(dockOrder));
}
}  // namespace editor
