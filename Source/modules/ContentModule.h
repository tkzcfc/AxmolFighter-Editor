#pragma once

#include "modules/PanelModule.h"

#include <cstddef>
#include <string>

namespace editor
{
class ContentModule : public PanelModule
{
public:
    ContentModule();

private:
    void drawContent(EditorContext& context) override;
    void drawDocumentTabs(EditorContext& context);
    void drawActiveDocument(EditorContext& context);

    std::string m_statusMessage;
    std::size_t m_lastTabActiveIndex         = static_cast<std::size_t>(-1);
    std::size_t m_seenDocumentActiveRevision = 0;
    bool m_preserveActiveTabSelection        = false;
};
}  // namespace editor
