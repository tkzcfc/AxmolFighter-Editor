#pragma once

#include "asset_browser/AssetFileTypeRegistry.h"

namespace editor
{
class DocumentEditorRegistry;

std::vector<AssetFileTypeDescriptor> builtinAssetFileTypes();
void registerBuiltinDocumentEditors(DocumentEditorRegistry& registry);
}  // namespace editor
