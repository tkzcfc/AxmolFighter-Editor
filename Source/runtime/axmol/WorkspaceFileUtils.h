#pragma once

#include <string>

namespace workspace
{
class Workspace;
}

namespace editor
{
bool validateWorkspaceRoot(const workspace::Workspace& snapshot, std::string& error);
bool installWorkspaceFileUtils(std::string& error);
void clearWorkspaceCaches();
}  // namespace editor
