#pragma once

#include "workspace/Workspace.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace editor
{
// A dialog keeps its original workspace and physical source until confirmation.
class AssetWritePlan
{
public:
    void begin(const std::filesystem::path& logicalDirectory,
               std::optional<std::size_t> mount,
               const std::filesystem::path& source = {});
    const std::vector<std::size_t>& destinations() const;
    const workspace::Mount& destination(std::size_t index) const;
    bool selected(std::size_t index) const;
    void select(std::size_t index);
    const std::filesystem::path& source() const;
    bool validateSource(std::string& message) const;
    bool prepareTarget(const std::filesystem::path& root,
                       const std::filesystem::path& fileName,
                       bool unique,
                       std::filesystem::path& target,
                       std::string& message) const;

private:
    std::shared_ptr<const workspace::Workspace> m_snapshot;
    std::filesystem::path m_directory;
    std::filesystem::path m_source;
    std::vector<std::size_t> m_destinations;
    std::optional<std::size_t> m_selected;
};
}  // namespace editor
