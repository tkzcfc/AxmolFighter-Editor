#include "core/WorkspaceService.h"

#include "asset_browser/AssetBrowserService.h"
#include "asset_browser/AssetSelectionService.h"
#include "core/EditorContext.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "features/combat/session/BoxEditorSessionService.h"
#include "runtime/axmol/WorkspaceFileUtils.h"
#include "workspace/Workspace.h"

#include <utility>

namespace editor
{
bool WorkspaceService::apply(EditorContext& context, std::shared_ptr<const workspace::Workspace> snapshot,
                             std::string& error)
{
    error.clear();
    if (!snapshot)
    {
        error = "No workspace supplied.";
        return false;
    }
    if (!validateWorkspaceRoot(*snapshot, error) || !snapshot->saveLocal(error))
        return false;

    auto& registry = context.documents();
    while (!registry.documents().empty())
    {
        if (!registry.closeDocument(registry.documents().size() - 1, error, true))
            return false;
    }
    auto& services = context.services();
    services.get<DocumentEditorRegistry>()->synchronizeActiveDocument(context, nullptr);
    services.get<BoxEditorSessionService>()->clear();
    services.get<AssetSelectionService>()->clearSelection();
    workspace::publish(std::move(snapshot));
    context.settings() = ProjectSettings{};
    clearWorkspaceCaches();
    services.get<AssetBrowserService>()->refresh(context.settings().resolvedResourceRoot());
    return true;
}
}  // namespace editor
