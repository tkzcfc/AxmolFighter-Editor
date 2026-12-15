#pragma once

#include "asset_browser/FolderAsset.h"
#include "workspace/Workspace.h"

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace editor
{
struct AssetScanProgress
{
    std::atomic<std::size_t> completed{0};
    std::atomic<std::size_t> total{0};
};

class AssetTreeScan
{
public:
    AssetTreeScan(std::shared_ptr<const workspace::Workspace> snapshot,
                  std::optional<std::size_t> mount,
                  AssetScanProgress& progress);
    std::unique_ptr<FolderAsset> scan(const std::filesystem::path& root) const;

private:
    std::unique_ptr<FolderAsset> scanDirectory(const std::filesystem::path& logical,
                                               const std::filesystem::path& physical) const;
    std::vector<AssetOrigin> origins(const std::filesystem::path& logical) const;

    std::shared_ptr<const workspace::Workspace> m_snapshot;
    std::optional<std::size_t> m_mount;
    AssetScanProgress& m_progress;
};
}  // namespace editor
