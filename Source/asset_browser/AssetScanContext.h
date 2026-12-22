#pragma once

#include "asset_browser/Asset.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace editor
{
std::string assetLowerString(std::string value);
std::string assetLowerExtension(const std::filesystem::path& path);
// Folders first, then expandable assets, then case-insensitive display names.
void sortAssets(std::vector<std::unique_ptr<Asset>>& assets);

// The files of one logical directory as scanners see them. Files are addressed by index;
// lowercase names and extensions are computed once here instead of per scanner query.
class AssetScanContext
{
public:
    AssetScanContext(const std::filesystem::path& logicalDirectory, const std::vector<std::filesystem::path>& files);

    std::size_t fileCount() const;
    const std::filesystem::path& file(std::size_t index) const;
    const std::string& lowerExtension(std::size_t index) const;

    // Paths that differ only in case or redundant components claim each other.
    bool isConsumed(std::size_t index) const;
    void consume(std::size_t index);
    std::optional<std::size_t> findSibling(const std::string& fileName) const;
    std::filesystem::path relativePath(const std::filesystem::path& path) const;
    std::unique_ptr<Asset> createFileAsset(std::size_t index) const;

private:
    const std::filesystem::path& m_logicalDirectory;
    const std::vector<std::filesystem::path>& m_files;
    std::vector<std::string> m_lowerExtensions;
    std::unordered_map<std::string, std::size_t> m_filesByName;
    // Index of the first file sharing each file's normalized case-insensitive path.
    std::vector<std::size_t> m_consumeGroups;
    std::vector<bool> m_consumed;
};
}  // namespace editor
