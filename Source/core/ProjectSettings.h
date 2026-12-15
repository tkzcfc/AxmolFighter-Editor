#pragma once

#include <filesystem>
#include <string>

namespace workspace
{
class Workspace;
}

namespace editor
{
class ProjectSettings
{
public:
    ProjectSettings();
    static std::filesystem::path anchorFor(const workspace::Workspace& snapshot);
    // Atlas readers derive texture references from the supplied name, so keep its logical directory.
    static std::string previewReference(const std::string& reference);
    static std::filesystem::path previewFile(const std::string& reference);

    const std::string& resourceRoot() const;
    const std::string& configRoot() const;

    std::filesystem::path resolvedResourceRoot() const;
    std::filesystem::path resolvedConfigRoot() const;

private:
    std::string m_resourceRoot;
    std::filesystem::path m_anchor;
};
}  // namespace editor
