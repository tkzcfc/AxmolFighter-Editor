#include "scene/inspector/SceneNodeInspectorState.h"

#include "scene/SceneDocument.h"

namespace editor
{
bool SceneNodeInspectorState::ownsEdit(const SceneDocument& document) const
{
    return !activeEditKey.empty() && document.ownsUndoTransaction(transactionGeneration);
}

void SceneNodeInspectorState::clearEdit()
{
    activeEditKey.clear();
    transactionGeneration = 0;
}

void SceneNodeInspectorState::invalidateLostEdit(const SceneDocument& document)
{
    if (!activeEditKey.empty() && !ownsEdit(document))
    {
        // Retire ImGui's in-progress input buffer along with the superseded transaction.
        ++inputRevision;
        clearEdit();
    }
}

void SceneNodeInspectorState::finishEdit(SceneDocument& document)
{
    if (ownsEdit(document))
        document.commitUndoTransaction();
    if (!activeEditKey.empty())
        ++inputRevision;
    clearEdit();
}
}  // namespace editor
