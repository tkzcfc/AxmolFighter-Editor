#pragma once

#include "core/IService.h"

#include <string>
#include <vector>

namespace editor
{
namespace panel_id
{
inline constexpr const char* Content = "Content";
inline constexpr const char* SceneHierarchy = "Scene Hierarchy";
inline constexpr const char* Inspector = "Inspector";
inline constexpr const char* Assets = "Assets";
inline constexpr const char* ShapeList = "Shape List";
inline constexpr const char* AssetPreview = "Asset Preview";
inline constexpr const char* Log = "Log";
inline constexpr const char* NpkExporter = "NPK Exporter";
inline constexpr const char* EditorSettings = "Editor Settings";
}  // namespace panel_id

enum class PanelDock
{
    None,
    Left,
    AssetPreview,
    Bottom,
    Center,
    Right
};

enum class PanelMenu
{
    None,
    Window,
    Tools,
    File
};

struct PanelDescriptor
{
    std::string panelId;
    std::string title;
    PanelDock dock;
    PanelMenu menu;
    bool toggleable;
    bool openByDefault;
};

class PanelCatalog final : public IService
{
public:
    PanelCatalog(std::vector<PanelDescriptor> panels, std::vector<std::string> dockOrder);

    const std::vector<PanelDescriptor>& panels() const { return m_panels; }
    const std::vector<std::string>& dockOrder() const { return m_dockOrder; }
    const PanelDescriptor& at(const std::string& panelId) const;

private:
    std::vector<PanelDescriptor> m_panels;
    std::vector<std::string> m_dockOrder;
};
}  // namespace editor
