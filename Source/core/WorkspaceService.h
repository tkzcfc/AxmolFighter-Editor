#pragma once

#include "core/IService.h"

#include <memory>
#include <string>

namespace workspace
{
class Workspace;
}

namespace editor
{
class EditorContext;

class WorkspaceService final : public IService
{
public:
    // Called from DocumentCloseService's confirmed callback, including explicit discard.
    bool apply(EditorContext& context, std::shared_ptr<const workspace::Workspace> snapshot, std::string& error);
};
}  // namespace editor
