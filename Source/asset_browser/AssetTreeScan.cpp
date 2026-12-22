#include "asset_browser/AssetTreeScan.h"
#include "framework/documents/IEditorDocument.h"

#include "3rd/vfs/VirtualFileSystem.h"
#include "asset_browser/AssetScanContext.h"
#include "asset_browser/IAssetScanner.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace editor
{
namespace fs = std::filesystem;
namespace
{
struct Listing
{
    fs::path logical;
    fs::path physical;
    std::vector<AssetOrigin> origins;
    bool mergedDirectory = false;
    fs::path absolutePath;
    std::vector<fs::path> files;
    std::unordered_map<fs::path, std::vector<AssetOrigin>> fileOrigins;
    std::vector<std::unique_ptr<Listing>> directories;
};

std::string keyFor(const fs::path& logical)
{
    return "/" + IEditorDocument::pathText(logical);
}

std::vector<AssetOrigin> makeOrigins(const workspace::Workspace& snapshot, const std::vector<workspace::Source>& sources)
{
    std::vector<AssetOrigin> result;
    result.reserve(sources.size());
    for (const auto& source : sources)
        result.push_back({snapshot.mounts()[source.index].id, source.path, source.writable});
    return result;
}

std::vector<AssetOrigin> makeOrigins(const workspace::Workspace& snapshot,
                                     const std::vector<workspace::ChildSource>& sources)
{
    std::vector<AssetOrigin> result;
    result.reserve(sources.size());
    for (const auto& [source, kind] : sources)
        result.push_back({snapshot.mounts()[source.index].id, source.path, source.writable});
    return result;
}

std::unique_ptr<Listing> listDirectory(const std::shared_ptr<const workspace::Workspace>& snapshot,
                                       std::optional<std::size_t> mountIndex,
                                       const fs::path& logical,
                                       const fs::path& physical,
                                       std::size_t& directoryCount)
{
    const auto directoryKey = keyFor(logical);
    const auto workspaceListing = snapshot ? snapshot->listDirectory(directoryKey) : workspace::DirectoryListing{};
    auto listing      = std::make_unique<Listing>();
    listing->logical  = logical;
    listing->physical = physical;
    listing->origins  = snapshot ? makeOrigins(*snapshot, workspaceListing.sources) : std::vector<AssetOrigin>{};
    listing->mergedDirectory = !mountIndex && listing->origins.size() > 1;
    listing->absolutePath    = physical;
    if (listing->absolutePath.empty() && !listing->origins.empty())
        listing->absolutePath = listing->origins.front().path;
    ++directoryCount;

    std::vector<std::pair<fs::path, fs::path>> directories;
    if (snapshot && !mountIndex)
    {
        vfs::Error error;
        const auto entries = snapshot->vfs().list(directoryKey, &error);
        if (error != vfs::Error::OK)
            throw std::runtime_error(directoryKey + ": " + vfs::errorMessage(error));
        for (const auto& entry : entries)
        {
            const fs::path child = logical / fs::u8path(entry.name);
            if (entry.type == vfs::FileType::DIR)
            {
                directories.emplace_back(child, fs::path{});
                continue;
            }
            const auto found = workspaceListing.children.find(entry.name);
            if (found == workspaceListing.children.end())
                continue;
            auto sources = makeOrigins(*snapshot, found->second);
            const auto file = sources.front().path;
            listing->files.push_back(file);
            listing->fileOrigins.emplace(file, std::move(sources));
        }
    }
    else
    {
        std::error_code error;
        fs::directory_iterator iterator(physical, error);
        if (error)
            throw std::system_error(error, physical.string());
        for (const auto end = fs::directory_iterator{}; iterator != end; iterator.increment(error))
        {
            if (error)
                throw std::system_error(error, physical.string());
            const auto path = iterator->path();
            const auto status = iterator->symlink_status(error);
            if (error || fs::is_symlink(status) || (!fs::is_directory(status) && !fs::is_regular_file(status)))
                continue;
            std::vector<AssetOrigin> sources;
            if (snapshot)
            {
                // A mount view lists only entries the workspace can address, such as portable names.
                const auto found = workspaceListing.children.find(IEditorDocument::pathText(path.filename()));
                if (found == workspaceListing.children.end() ||
                    std::none_of(found->second.begin(), found->second.end(),
                                 [&path](const workspace::ChildSource& child) { return child.source.path == path; }))
                    continue;
                sources = makeOrigins(*snapshot, found->second);
            }
            if (fs::is_directory(status))
                directories.emplace_back(logical / path.filename(), path);
            else
            {
                listing->files.push_back(path);
                listing->fileOrigins.emplace(path, std::move(sources));
            }
        }
    }

    for (const auto& [child, childPhysical] : directories)
        listing->directories.push_back(listDirectory(snapshot, mountIndex, child, childPhysical, directoryCount));
    return listing;
}

void collectListings(const Listing& listing, std::vector<const Listing*>& output)
{
    output.push_back(&listing);
    for (const auto& child : listing.directories)
        collectListings(*child, output);
}

// Scans only the files of one directory. Each call owns its folder and scan context, and the
// scanners are stateless, so distinct directories can be scanned on different threads.
std::unique_ptr<FolderAsset> scanFiles(const Listing& listing, const std::vector<std::unique_ptr<IAssetScanner>>& scanners)
{
    auto folder             = std::make_unique<FolderAsset>();
    folder->relativePath    = listing.logical;
    folder->primaryFile     = listing.logical;
    folder->name            = IEditorDocument::pathText(listing.logical.filename());
    folder->displayName     = folder->name;
    folder->origins         = listing.origins;
    folder->mergedDirectory = listing.mergedDirectory;
    folder->absolutePath    = listing.absolutePath;

    AssetScanContext context(listing.logical, listing.files);
    for (const auto& scanner : scanners)
        scanner->scan(context, folder->children);
    for (auto& asset : folder->children)
    {
        asset->origins = listing.fileOrigins.at(asset->absolutePath);
        for (auto& child : asset->children)
            child->origins = asset->origins;
    }
    return folder;
}

std::vector<std::unique_ptr<FolderAsset>> scanAllFiles(const std::vector<const Listing*>& listings,
                                                       AssetScanProgress& progress)
{
    const auto scanners = createDefaultAssetScanners();
    std::vector<std::unique_ptr<FolderAsset>> folders(listings.size());
    std::atomic<std::size_t> next{0};
    std::mutex failureMutex;
    std::exception_ptr failure;
    const auto work = [&] {
        for (std::size_t index = next.fetch_add(1, std::memory_order_relaxed); index < listings.size();
             index = next.fetch_add(1, std::memory_order_relaxed))
        {
            try
            {
                folders[index] = scanFiles(*listings[index], scanners);
            }
            catch (...)
            {
                const std::lock_guard lock(failureMutex);
                if (!failure)
                    failure = std::current_exception();
                // Stop handing out work; the scan fails as a whole.
                next.store(listings.size(), std::memory_order_relaxed);
                return;
            }
            progress.completed.fetch_add(1, std::memory_order_relaxed);
        }
    };

    const std::size_t workerCount =
        std::min<std::size_t>(std::max(1u, std::thread::hardware_concurrency()), listings.size());
    std::vector<std::thread> workers;
    workers.reserve(workerCount - 1);
    for (std::size_t index = 1; index < workerCount; ++index)
        workers.emplace_back(work);
    work();
    for (auto& worker : workers)
        worker.join();
    if (failure)
        std::rethrow_exception(failure);
    return folders;
}

// Attaches subfolders in listing order. Listings are in pre-order, so a directory's
// subtree occupies the indices right after it.
std::unique_ptr<FolderAsset> assemble(const Listing& listing,
                                      std::vector<std::unique_ptr<FolderAsset>>& folders,
                                      std::size_t& index)
{
    auto folder = std::move(folders[index++]);
    std::vector<std::unique_ptr<Asset>> children;
    children.reserve(listing.directories.size() + folder->children.size());
    for (const auto& child : listing.directories)
        children.push_back(assemble(*child, folders, index));
    for (auto& asset : folder->children)
        children.push_back(std::move(asset));
    folder->children = std::move(children);
    sortAssets(folder->children);
    return folder;
}
}  // namespace

AssetTreeScan::AssetTreeScan(std::shared_ptr<const workspace::Workspace> snapshot,
                             std::optional<std::size_t> mount,
                             AssetScanProgress& progress)
    : m_snapshot(std::move(snapshot)), m_mount(mount), m_progress(progress)
{}

std::unique_ptr<FolderAsset> AssetTreeScan::scan(const fs::path& root) const
{
    m_progress.total.store(0, std::memory_order_relaxed);
    m_progress.completed.store(0, std::memory_order_relaxed);
    fs::path logical;
    fs::path physical = m_snapshot ? fs::path{} : root;
    if (m_mount)
    {
        const auto& mount = m_snapshot->mounts().at(*m_mount);
        logical = fs::u8path(mount.point).relative_path();
        physical = mount.directory;
    }

    std::size_t directoryCount = 0;
    const auto listing = listDirectory(m_snapshot, m_mount, logical, physical, directoryCount);
    m_progress.total.store(directoryCount, std::memory_order_release);
    std::vector<const Listing*> listings;
    listings.reserve(directoryCount);
    collectListings(*listing, listings);
    auto folders = scanAllFiles(listings, m_progress);
    std::size_t index = 0;
    auto tree = assemble(*listing, folders, index);
    if (m_mount)
    {
        const auto& mount = m_snapshot->mounts().at(*m_mount);
        tree->name = mount.id;
        tree->displayName = mount.point;
    }
    else
    {
        tree->name = "Content";
        tree->displayName = tree->name;
    }
    return tree;
}
}  // namespace editor
