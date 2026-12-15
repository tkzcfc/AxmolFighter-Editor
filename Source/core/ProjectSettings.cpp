#include "core/ProjectSettings.h"

#include "workspace/Workspace.h"

#include <vfs/Path.h>

namespace editor
{
namespace
{
std::string referenceKey(const workspace::Workspace& snapshot, const std::string& reference)
{
    if (reference.empty() || reference.find('\0') != std::string::npos)
        return {};
    const auto path = std::filesystem::u8path(reference);
    if (path.is_absolute())
    {
        const auto key = snapshot.keyFor(path);
        if (!key.empty())
            return key;
    }
    std::string key;
    if (path.has_root_name() || vfs::Path::normalize(reference, key) != vfs::Error::OK || key == "/")
        return {};
    return key;
}
}  // namespace

std::string ProjectSettings::previewReference(const std::string& reference)
{
    const auto snapshot = workspace::current();
    if (!snapshot)
        return reference;
    const auto key = referenceKey(*snapshot, reference);
    return key.empty() || snapshot->resolve(key).empty() ? std::string{} : key;
}

std::filesystem::path ProjectSettings::previewFile(const std::string& reference)
{
    const auto snapshot = workspace::current();
    if (!snapshot)
        return std::filesystem::u8path(reference);
    const auto key = referenceKey(*snapshot, reference);
    return key.empty() ? std::filesystem::path{} : snapshot->resolve(key);
}

ProjectSettings::ProjectSettings()
{
    // A context constructed outside the application (e.g. a document test) has no workspace.
    if (const auto snapshot = workspace::current())
    {
        m_anchor = anchorFor(*snapshot);
        const auto utf8 = m_anchor.generic_u8string();
        m_resourceRoot.assign(utf8.begin(), utf8.end());
    }
}

std::filesystem::path ProjectSettings::anchorFor(const workspace::Workspace& snapshot)
{
    for (const auto& mount : snapshot.mounts())
        if (mount.point == "/")
            return mount.directory;
    return {};
}

const std::string& ProjectSettings::resourceRoot() const
{
    return m_resourceRoot;
}

const std::string& ProjectSettings::configRoot() const
{
    return m_resourceRoot;
}

std::filesystem::path ProjectSettings::resolvedResourceRoot() const
{
    return m_anchor;
}

std::filesystem::path ProjectSettings::resolvedConfigRoot() const
{
    return m_anchor;
}
}  // namespace editor
