#include "modules/PanelVisibilityService.h"

#include "framework/panels/PanelCatalog.h"

#include <utility>

namespace editor
{
void PanelVisibilityService::applyDefaults(const PanelCatalog& catalog)
{
    m_openPanels.clear();
    for (const auto& panel : catalog.panels())
        setOpen(panel.panelId, panel.openByDefault);
}

void PanelVisibilityService::open(std::string panelId)
{
    setOpen(std::move(panelId), true);
}

void PanelVisibilityService::close(std::string panelId)
{
    setOpen(std::move(panelId), false);
}

void PanelVisibilityService::setOpen(std::string panelId, bool open)
{
    m_openPanels[std::move(panelId)] = open;
}

bool PanelVisibilityService::isOpen(const std::string& panelId) const
{
    const auto it = m_openPanels.find(panelId);
    return it != m_openPanels.end() && it->second;
}
}  // namespace editor
