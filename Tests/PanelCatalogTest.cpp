#include "app/BuiltinDocumentFeatures.h"
#include "app/BuiltinPanels.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "framework/panels/PanelCatalog.h"
#include "modules/PanelVisibilityService.h"

#include "doctest/doctest.h"

#include <string>
#include <vector>

namespace editor
{
TEST_CASE("Built-in panels preserve menu entries and independent docking order")
{
    DocumentEditorRegistry editors;
    registerBuiltinDocumentEditors(editors);
    const auto catalog = makeBuiltinPanels(editors);
    REQUIRE(catalog->panels().size() == 11);

    const auto menuIds = [&](PanelMenu menu) {
        std::vector<std::string> ids;
        for (const auto& panel : catalog->panels())
        {
            if (panel.menu == menu)
                ids.push_back(panel.panelId);
        }
        return ids;
    };
    const std::vector<std::string> window = {"Content", "Scene Hierarchy", "Inspector", "Assets", "Shape List",
                                             "Log", "Animation Timeline", "Box Timeline"};
    CHECK(menuIds(PanelMenu::Window) == window);
    CHECK(menuIds(PanelMenu::None) == std::vector<std::string>{"Asset Preview"});
    CHECK(menuIds(PanelMenu::File) == std::vector<std::string>{"Editor Settings"});
    CHECK(menuIds(PanelMenu::Tools) == std::vector<std::string>{"NPK Exporter"});

    const std::vector<std::string> docks = {"Assets", "Asset Preview", "Shape List", "Log", "Animation Timeline",
                                            "Box Timeline", "Scene Hierarchy", "Content", "Inspector"};
    CHECK(catalog->dockOrder() == docks);
    const auto checkPanel = [&](const char* id, PanelDock dock, bool toggleable, bool openByDefault) {
        CAPTURE(id);
        const auto& panel = catalog->at(id);
        CHECK(panel.panelId == id);
        CHECK(panel.title == id);
        CHECK(panel.dock == dock);
        CHECK(panel.toggleable == toggleable);
        CHECK(panel.openByDefault == openByDefault);
    };
    checkPanel("Assets", PanelDock::Left, false, true);
    checkPanel("Asset Preview", PanelDock::AssetPreview, false, true);
    checkPanel("Shape List", PanelDock::Bottom, false, true);
    checkPanel("Log", PanelDock::Bottom, true, true);
    checkPanel("Animation Timeline", PanelDock::Bottom, true, true);
    checkPanel("Box Timeline", PanelDock::Bottom, true, true);
    checkPanel("Scene Hierarchy", PanelDock::Bottom, false, true);
    checkPanel("Content", PanelDock::Center, false, true);
    checkPanel("Inspector", PanelDock::Right, false, true);
    checkPanel("NPK Exporter", PanelDock::None, true, false);
    checkPanel("Editor Settings", PanelDock::None, false, false);
}

TEST_CASE("Applying panel defaults again restores closed timelines and log and hides optional windows")
{
    DocumentEditorRegistry editors;
    registerBuiltinDocumentEditors(editors);
    const auto catalog = makeBuiltinPanels(editors);
    PanelVisibilityService visibility;
    const auto checkDefaults = [&] {
        CHECK(visibility.isOpen("Asset Preview"));
        CHECK(visibility.isOpen("Log"));
        CHECK(visibility.isOpen("Animation Timeline"));
        CHECK(visibility.isOpen("Box Timeline"));
        CHECK_FALSE(visibility.isOpen("Editor Settings"));
        CHECK_FALSE(visibility.isOpen("NPK Exporter"));
    };
    visibility.applyDefaults(*catalog);
    checkDefaults();
    visibility.close("Asset Preview");
    visibility.close("Log");
    visibility.close("Animation Timeline");
    visibility.close("Box Timeline");
    visibility.open("Editor Settings");
    visibility.open("NPK Exporter");
    visibility.applyDefaults(*catalog);
    checkDefaults();
}
}  // namespace editor
