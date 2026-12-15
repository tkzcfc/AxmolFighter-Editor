#pragma once

#include "framework/documents/IEditorDocument.h"
#include "workspace/Workspace.h"

namespace editor
{
class WorkspaceDocument : public IEditorDocument
{
public:
    bool isReadOnly() const final { return readOnlyPath(path()); }

protected:
    static bool requireWritable(const std::filesystem::path& target, std::string& error)
    {
        if (!readOnlyPath(target))
            return true;
        error = "The workspace does not allow writing to this file.";
        return false;
    }

private:
    static bool readOnlyPath(const std::filesystem::path& physical)
    {
        // A shadowed file keeps the permissions of its own mount.
        const auto snapshot = workspace::current();
        return snapshot && !physical.empty() && !snapshot->canWrite(physical);
    }
};
}  // namespace editor
