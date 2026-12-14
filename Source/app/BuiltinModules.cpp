#include "app/BuiltinModules.h"

#include "modules/AssetBrowserModule.h"
#include "modules/AssetPreviewModule.h"
#include "modules/ContentModule.h"
#include "modules/DockingLayoutModule.h"
#include "modules/DocumentCloseDialogModule.h"
#include "modules/DocumentEditorPanelsModule.h"
#include "modules/EditorSettingsModule.h"
#include "modules/InspectorModule.h"
#include "modules/LoadingOverlayModule.h"
#include "modules/LogModule.h"
#include "modules/MainMenuModule.h"
#include "modules/ModalDialogModule.h"
#include "modules/ModuleHost.h"
#include "modules/NpkExporterModule.h"
#include "modules/SceneHierarchyModule.h"
#include "modules/ShapeListModule.h"

#include <memory>

namespace editor
{
void registerBuiltinModules(ModuleHost& modules)
{
    modules.add(std::make_unique<MainMenuModule>());
    modules.add(std::make_unique<NpkExporterModule>());
    modules.add(std::make_unique<DockingLayoutModule>());
    modules.add(std::make_unique<DocumentEditorPanelsModule>());
    modules.add(std::make_unique<LogModule>());
    modules.add(std::make_unique<EditorSettingsModule>());
    modules.add(std::make_unique<ContentModule>());
    modules.add(std::make_unique<InspectorModule>());
    modules.add(std::make_unique<AssetBrowserModule>());
    modules.add(std::make_unique<AssetPreviewModule>());
    modules.add(std::make_unique<SceneHierarchyModule>());
    modules.add(std::make_unique<ShapeListModule>());
    modules.add(std::make_unique<DocumentCloseDialogModule>());
    modules.add(std::make_unique<ModalDialogModule>());
    modules.add(std::make_unique<LoadingOverlayModule>());
}
}  // namespace editor
