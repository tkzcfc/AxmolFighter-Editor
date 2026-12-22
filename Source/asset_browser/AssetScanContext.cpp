#include "asset_browser/AssetScanContext.h"
#include "framework/documents/IEditorDocument.h"

#include "asset_browser/AssetFileTypeRegistry.h"

#include <algorithm>
#include <cctype>
#include <system_error>
#include <utility>

namespace editor
{
namespace
{
std::string assetLowerFilename(const std::filesystem::path& path)
{
    return assetLowerString(IEditorDocument::pathText(path.filename()));
}

std::string assetNormalizedPathKey(const std::filesystem::path& path)
{
    return assetLowerString(IEditorDocument::pathText(path.lexically_normal()));
}

struct SortEntry
{
    bool directory;
    bool expandable;
    std::string lowerName;
    std::unique_ptr<Asset> asset;
};
}  // namespace

std::string assetLowerString(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

std::string assetLowerExtension(const std::filesystem::path& path)
{
    return assetLowerString(IEditorDocument::pathText(path.extension()));
}

void sortAssets(std::vector<std::unique_ptr<Asset>>& assets)
{
    std::vector<SortEntry> entries;
    entries.reserve(assets.size());
    for (auto& asset : assets)
    {
        const bool directory = asset->isDirectory();
        const bool expandable = directory || !asset->children.empty();
        auto lowerName = assetLowerString(asset->displayName.empty() ? asset->name : asset->displayName);
        entries.push_back({directory, expandable, std::move(lowerName), std::move(asset)});
    }
    std::sort(entries.begin(), entries.end(), [](const SortEntry& lhs, const SortEntry& rhs) {
        if (lhs.directory != rhs.directory)
            return lhs.directory;
        if (lhs.expandable != rhs.expandable)
            return lhs.expandable;
        return lhs.lowerName < rhs.lowerName;
    });
    for (std::size_t index = 0; index < entries.size(); ++index)
        assets[index] = std::move(entries[index].asset);
}

AssetScanContext::AssetScanContext(const std::filesystem::path& logicalDirectory,
                                   const std::vector<std::filesystem::path>& files)
    : m_logicalDirectory(logicalDirectory), m_files(files), m_consumed(files.size(), false)
{
    m_lowerExtensions.reserve(files.size());
    m_consumeGroups.reserve(files.size());
    std::unordered_map<std::string, std::size_t> groups;
    for (std::size_t index = 0; index < files.size(); ++index)
    {
        m_lowerExtensions.push_back(assetLowerExtension(files[index]));
        // A later file with the same lowercase name replaces the earlier sibling match.
        m_filesByName[assetLowerFilename(files[index])] = index;
        m_consumeGroups.push_back(groups.try_emplace(assetNormalizedPathKey(files[index]), index).first->second);
    }
}

std::size_t AssetScanContext::fileCount() const
{
    return m_files.size();
}

const std::filesystem::path& AssetScanContext::file(std::size_t index) const
{
    return m_files.at(index);
}

const std::string& AssetScanContext::lowerExtension(std::size_t index) const
{
    return m_lowerExtensions.at(index);
}

bool AssetScanContext::isConsumed(std::size_t index) const
{
    return m_consumed.at(m_consumeGroups.at(index));
}

void AssetScanContext::consume(std::size_t index)
{
    m_consumed.at(m_consumeGroups.at(index)) = true;
}

std::optional<std::size_t> AssetScanContext::findSibling(const std::string& fileName) const
{
    const auto it = m_filesByName.find(assetLowerString(fileName));
    if (it == m_filesByName.end())
        return std::nullopt;
    return it->second;
}

std::filesystem::path AssetScanContext::relativePath(const std::filesystem::path& path) const
{
    // Siblings in a merged directory can live on different physical volumes.
    return m_logicalDirectory / path.filename();
}

std::unique_ptr<Asset> AssetScanContext::createFileAsset(std::size_t index) const
{
    const auto& path = file(index);
    std::error_code error;
    std::unique_ptr<Asset> result = AssetFileTypeRegistry::instance().createAssetForPath(path);
    result->absolutePath          = path.lexically_normal();
    result->relativePath          = relativePath(result->absolutePath);
    result->primaryFile           = result->relativePath;
    result->name                  = IEditorDocument::pathText(result->absolutePath.filename());
    result->displayName           = result->name;
    result->sizeBytes             = std::filesystem::file_size(result->absolutePath, error);
    if (error)
        result->sizeBytes = 0;
    return result;
}
}  // namespace editor
