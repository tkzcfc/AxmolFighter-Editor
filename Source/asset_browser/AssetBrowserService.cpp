#include "asset_browser/AssetBrowserService.h"
#include "framework/documents/IEditorDocument.h"

#include "asset_browser/AssetTreeScan.h"
#include "base/Director.h"
#include "base/JobSystem.h"

#include <exception>
#include <system_error>
#include <utility>

namespace editor
{
namespace
{
struct AssetScanResult
{
    std::unique_ptr<FolderAsset> root;
    std::string message;
};
}  // namespace

bool AssetBrowserService::rootExists(const std::filesystem::path& root) const
{
    std::error_code error;
    return workspace::current() || std::filesystem::is_directory(root, error);
}

void AssetBrowserService::setMountView(const std::filesystem::path& root, std::optional<std::size_t> mount)
{
    const auto snapshot = workspace::current();
    if (mount && (!snapshot || *mount >= snapshot->mounts().size()))
        return;
    m_snapshot = snapshot;
    m_mount    = mount;
    refresh(root);
}

std::optional<std::size_t> AssetBrowserService::mountView() const
{
    return m_snapshot == workspace::current() ? m_mount : std::nullopt;
}

bool AssetBrowserService::refresh(const std::filesystem::path& root, std::string* message)
{
    const auto snapshot = workspace::current();
    if (snapshot != m_snapshot)
        m_mount.reset();
    m_snapshot = snapshot;
    m_root     = root.lexically_normal();

    // Only the current generation has an owner. A superseded job cannot publish a tree or touch the service.
    m_generation                    = std::make_shared<ScanGeneration>();
    m_generation->root              = std::make_unique<FolderAsset>();
    m_generation->root->displayName = "Content";
    if (!rootExists(root))
    {
        m_generation->message = "Content root does not exist: " + IEditorDocument::pathText(root);
        if (message)
            *message = m_generation->message;
        return false;
    }

    m_generation->scanning                   = true;
    m_generation->message                    = "Scanning assets...";
    m_generation->progress                   = std::make_shared<AssetScanProgress>();
    auto result                              = std::make_shared<AssetScanResult>();
    std::weak_ptr<ScanGeneration> generation = m_generation;
    ax::Director::getInstance()->getJobSystem()->enqueue(
        [snapshot, mount = m_mount, normalizedRoot = m_root, result, progress = m_generation->progress] {
        try
        {
            result->root    = AssetTreeScan(snapshot, mount, *progress).scan(normalizedRoot);
            result->message = "Assets refreshed.";
        }
        catch (const std::exception& exception)
        {
            result->message = std::string("Asset scan failed: ") + exception.what();
        }
        catch (...)
        {
            result->message = "Asset scan failed: unknown error.";
        }
    }, [generation, snapshot, result] {
        const auto current = generation.lock();
        if (!current || snapshot != workspace::current())
            return;
        current->scanning = false;
        current->message  = std::move(result->message);
        if (result->root)
            current->root = std::move(result->root);
    });
    if (message)
        *message = m_generation->message;
    return true;
}

const Asset& AssetBrowserService::rootAsset(const std::filesystem::path& root)
{
    if (m_snapshot != workspace::current() || m_root != root.lexically_normal() || !m_generation->root)
        refresh(root);
    return *m_generation->root;
}

const Asset* AssetBrowserService::findAsset(const std::filesystem::path& relativePath) const
{
    if (m_snapshot != workspace::current() || !m_generation->root || m_generation->scanning)
        return nullptr;
    return findAssetRecursive(*m_generation->root, relativePath.lexically_normal());
}

std::filesystem::path AssetBrowserService::normalizeRelativeDirectory(
    const std::filesystem::path& relativeDirectory) const
{
    const std::filesystem::path normalized = relativeDirectory.lexically_normal();
    if (normalized.empty() || normalized == "." || normalized.has_root_path())
        return {};
    for (const auto& part : normalized)
    {
        if (part == "..")
            return {};
    }
    return normalized;
}

bool AssetBrowserService::isScanning() const
{
    return m_generation->scanning && m_snapshot == workspace::current();
}

const std::string& AssetBrowserService::statusMessage() const
{
    return m_generation->message;
}

std::size_t AssetBrowserService::scanCompleted() const
{
    return m_generation->progress ? m_generation->progress->completed.load(std::memory_order_relaxed) : 0;
}

std::size_t AssetBrowserService::scanTotal() const
{
    return m_generation->progress ? m_generation->progress->total.load(std::memory_order_relaxed) : 0;
}

const Asset* AssetBrowserService::findAssetRecursive(const Asset& asset,
                                                     const std::filesystem::path& relativePath) const
{
    if (asset.relativePath == relativePath)
        return &asset;
    for (const auto& child : asset.children)
    {
        if (const auto* result = findAssetRecursive(*child, relativePath))
            return result;
    }
    return nullptr;
}
}  // namespace editor
