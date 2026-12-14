#pragma once

#include "asset_browser/AssetFileTypeRegistry.h"

namespace editor
{
class DocumentEditorRegistry;

void registerBuiltinDocumentEditors(DocumentEditorRegistry& registry);
}  // namespace editor
