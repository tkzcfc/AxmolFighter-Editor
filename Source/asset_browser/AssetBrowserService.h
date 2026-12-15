#pragma once

#include "asset_browser/FolderAsset.h"
#include "core/IService.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace workspace
{
class Workspace;
}

namespace editor
{
struct AssetScanProgress;

class AssetBrowserService final : public IService
{
public:
    bool rootExists(const std::filesystem::path& root) const;
    bool refresh(const std::filesystem::path& root, std::string* message = nullptr);
    void setMountView(const std::filesystem::path& root, std::optional<std::size_t> mount);
    std::optional<std::size_t> mountView() const;
    const Asset& rootAsset(const std::filesystem::path& root);
    const Asset* findAsset(const std::filesystem::path& relativePath) const;
    bool isScanning() const;
    const std::string& statusMessage() const;
    std::size_t scanCompleted() const;
    std::size_t scanTotal() const;
    std::filesystem::path normalizeRelativeDirectory(const std::filesystem::path& relativeDirectory) const;

private:
    struct ScanGeneration
    {
        std::unique_ptr<FolderAsset> root;
        std::shared_ptr<AssetScanProgress> progress;
        std::string message;
        bool scanning = false;
    };

    const Asset* findAssetRecursive(const Asset& asset, const std::filesystem::path& relativePath) const;

    std::filesystem::path m_root;
    std::shared_ptr<const workspace::Workspace> m_snapshot;
    std::optional<std::size_t> m_mount;
    std::shared_ptr<ScanGeneration> m_generation = std::make_shared<ScanGeneration>();
};
}  // namespace editor
