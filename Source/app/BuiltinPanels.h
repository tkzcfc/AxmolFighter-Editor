#pragma once

#include <memory>

namespace editor
{
class DocumentEditorRegistry;
class PanelCatalog;

std::shared_ptr<PanelCatalog> makeBuiltinPanels(const DocumentEditorRegistry& registry);
}  // namespace editor
