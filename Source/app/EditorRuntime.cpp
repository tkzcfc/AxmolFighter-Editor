#include "app/EditorRuntime.h"

#include "app/BuiltinDocumentFeatures.h"
#include "app/BuiltinModules.h"
#include "app/BuiltinPanels.h"
#include "asset_browser/AssetBrowserService.h"
#include "asset_browser/AssetSelectionService.h"
#include "features/combat/session/BoxEditorSessionService.h"
#include "core/ApplicationRestartService.h"
#include "core/EditorLogService.h"
#include "core/EditorPreferencesService.h"
#include "core/LayoutService.h"
#include "core/ModalDialogService.h"
#include "core/ShortcutRouting.h"
#include "core/WorkspaceService.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "framework/documents/DocumentCloseService.h"
#include "framework/panels/PanelCatalog.h"
#include "modules/PanelVisibilityService.h"
#include "scene/SceneNodeClipboardService.h"

#include <memory>

namespace editor
{
void EditorRuntime::initialize()
{
    if (m_initialized)
        return;

    m_context.services().add(std::make_shared<LayoutService>());
    auto panelVisibility = std::make_shared<PanelVisibilityService>();
    m_context.services().add(panelVisibility);
    m_context.services().add(std::make_shared<ApplicationRestartService>());
    m_context.services().add(std::make_shared<EditorPreferencesService>());
    m_context.services().add(std::make_shared<WorkspaceService>());
    m_context.services().add(std::make_shared<EditorLogService>());
    m_context.services().add(std::make_shared<DocumentCloseService>());
    m_context.services().add(std::make_shared<ModalDialogService>());
    m_context.services().add(std::make_shared<AssetBrowserService>());
    m_context.services().add(std::make_shared<AssetSelectionService>());
    m_context.services().add(std::make_shared<BoxEditorSessionService>());
    auto documentEditors = std::make_shared<DocumentEditorRegistry>();
    registerBuiltinDocumentEditors(*documentEditors);
    m_context.services().add(documentEditors);
    auto panels = makeBuiltinPanels(*documentEditors);
    m_context.services().add(panels);
    panelVisibility->applyDefaults(*panels);
    m_context.services().add(std::make_shared<SceneNodeClipboardService>());
    if (auto browser = m_context.services().get<AssetBrowserService>())
        browser->refresh(m_context.settings().resolvedResourceRoot());
    if (!m_modulesRegistered)
    {
        registerBuiltinModules(m_context.modules());
        m_modulesRegistered = true;
    }
    m_context.modules().attachAll(m_context);
    m_initialized = true;
}

void EditorRuntime::shutdown()
{
    if (!m_initialized)
        return;

    m_context.modules().detachAll(m_context);
    m_initialized = false;
}

void EditorRuntime::update(float deltaTime)
{
    m_context.modules().updateAll(m_context, deltaTime);
    m_context.tools().updateActive(m_context, deltaTime);
}

void EditorRuntime::renderImGui()
{
    ShortcutRoutingFrame shortcutRoutingFrame;
    m_context.modules().renderAll(m_context);
    m_context.tools().renderActive(m_context);
    m_context.modules().afterRenderAll(m_context);
}

EditorContext& EditorRuntime::context()
{
    return m_context;
}
}  // namespace editor
