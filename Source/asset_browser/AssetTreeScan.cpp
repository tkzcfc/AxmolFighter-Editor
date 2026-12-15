#include "asset_browser/AssetTreeScan.h"
#include "framework/documents/IEditorDocument.h"

#include "3rd/vfs/VirtualFileSystem.h"
#include "asset_browser/AssetScanContext.h"
#include "asset_browser/IAssetScanner.h"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace editor
{
namespace fs = std::filesystem;

AssetTreeScan::AssetTreeScan(std::shared_ptr<const workspace::Workspace> snapshot,
                             std::optional<std::size_t> mount,
                             AssetScanProgress& progress)
    : m_snapshot(std::move(snapshot)), m_mount(mount), m_progress(progress)
{}

std::unique_ptr<FolderAsset> AssetTreeScan::scan(const fs::path& root) const
{
    m_progress.total.store(1, std::memory_order_relaxed);
    m_progress.completed.store(0, std::memory_order_relaxed);
    if (m_mount)
    {
        const auto& mount = m_snapshot->mounts().at(*m_mount);
        auto tree         = scanDirectory(fs::u8path(mount.point).relative_path(), mount.directory);
        tree->name        = mount.id;
        tree->displayName = mount.point;
        return tree;
    }

    auto tree         = scanDirectory({}, m_snapshot ? fs::path{} : root);
    tree->name        = "Content";
    tree->displayName = tree->name;
    return tree;
}

std::vector<AssetOrigin> AssetTreeScan::origins(const fs::path& logical) const
{
    std::vector<AssetOrigin> result;
    if (m_snapshot)
    {
        for (const auto& source : m_snapshot->sources("/" + IEditorDocument::pathText(logical)))
            result.push_back({m_snapshot->mounts()[source.index].id, source.path, source.writable});
    }
    return result;
}

std::unique_ptr<FolderAsset> AssetTreeScan::scanDirectory(const fs::path& logical, const fs::path& physical) const
{
    auto folder             = std::make_unique<FolderAsset>();
    folder->relativePath    = logical;
    folder->primaryFile     = logical;
    folder->name            = IEditorDocument::pathText(logical.filename());
    folder->displayName     = folder->name;
    folder->origins         = origins(logical);
    folder->mergedDirectory = !m_mount && folder->origins.size() > 1;
    folder->absolutePath    = physical;
    if (physical.empty() && !folder->origins.empty())
        folder->absolutePath = folder->origins.front().path;

    std::vector<fs::path> files;
    std::vector<std::pair<fs::path, fs::path>> directories;
    std::unordered_map<fs::path, std::vector<AssetOrigin>> fileOrigins;
    if (m_snapshot && !m_mount)
    {
        const std::string key = "/" + IEditorDocument::pathText(logical);
        vfs::Error error;
        const auto entries = m_snapshot->vfs().list(key, &error);
        if (error != vfs::Error::OK)
            throw std::runtime_error(key + ": " + vfs::errorMessage(error));
        for (const auto& entry : entries)
        {
            const fs::path child = logical / fs::u8path(entry.name);
            if (entry.type == vfs::FileType::DIR)
                directories.emplace_back(child, fs::path{});
            else
            {
                auto sources = origins(child);
                if (sources.empty())
                    continue;
                files.push_back(sources.front().path);
                fileOrigins.emplace(files.back(), std::move(sources));
            }
        }
    }
    else
    {
        for (const auto& entry : fs::directory_iterator(physical))
        {
            const auto& path     = entry.path();
            const fs::path child = logical / path.filename();
            auto sources         = origins(child);
            if (entry.is_symlink() ||
                (m_snapshot && std::none_of(sources.begin(), sources.end(),
                                            [&path](const AssetOrigin& source) { return source.path == path; })))
                continue;
            if (entry.is_directory())
                directories.emplace_back(child, path);
            else if (entry.is_regular_file())
            {
                files.push_back(path);
                fileOrigins.emplace(path, std::move(sources));
            }
        }
    }

    m_progress.total.fetch_add(directories.size(), std::memory_order_relaxed);
    for (const auto& [child, path] : directories)
        folder->children.push_back(scanDirectory(child, path));

    std::unordered_map<std::string, fs::path> filesByName;
    for (const auto& file : files)
        filesByName[assetLowerFilename(file)] = file;

    std::set<std::string> consumed;
    AssetScanContext context(logical, files, filesByName, consumed);
    for (const auto& scanner : createDefaultAssetScanners())
        scanner->scan(context, folder->children);

    for (auto& asset : folder->children)
    {
        if (asset->isDirectory())
            continue;
        asset->origins = std::move(fileOrigins.at(asset->absolutePath));
        for (auto& child : asset->children)
            child->origins = asset->origins;
    }
    std::sort(folder->children.begin(), folder->children.end(), sortAssets);
    m_progress.completed.fetch_add(1, std::memory_order_relaxed);
    return folder;
}
}  // namespace editor
