#include "framework/panels/PanelCatalog.h"

#include <set>
#include <stdexcept>
#include <utility>

namespace editor
{
PanelCatalog::PanelCatalog(std::vector<PanelDescriptor> panels, std::vector<std::string> dockOrder)
    : m_panels(std::move(panels)), m_dockOrder(std::move(dockOrder))
{
    std::set<std::string> ids;
    std::set<std::string> titles;
    std::set<std::string> pendingDockIds;
    for (const auto& panel : m_panels)
    {
        if (panel.panelId.empty() || panel.title.empty())
            throw std::invalid_argument("Panel ID and title must be non-empty");
        if (!ids.insert(panel.panelId).second)
            throw std::invalid_argument("Duplicate panel ID: " + panel.panelId);
        if (!titles.insert(panel.title).second)
            throw std::invalid_argument("Duplicate panel title: " + panel.title);
        if (panel.dock != PanelDock::None)
            pendingDockIds.insert(panel.panelId);
    }

    for (const auto& id : m_dockOrder)
    {
        if (!pendingDockIds.erase(id))
            throw std::invalid_argument("Unexpected or repeated panel in dock order: " + id);
    }
    if (!pendingDockIds.empty())
        throw std::invalid_argument("Panel missing from dock order: " + *pendingDockIds.begin());
}

const PanelDescriptor& PanelCatalog::at(const std::string& panelId) const
{
    for (const auto& panel : m_panels)
    {
        if (panel.panelId == panelId)
            return panel;
    }
    throw std::out_of_range("Unknown panel ID: " + panelId);
}
}  // namespace editor
