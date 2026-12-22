#include "workspace/Workspace.h"

#include "3rd/vfs/Path.h"
#include "3rd/vfs/VirtualFileSystem.h"
#include "3rd/vfs/native/NativeUtils.h"
#include "rapidjson/encodings.h"
#include "rapidjson/memorystream.h"

#include <mutex>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace workspace
{
namespace fs = std::filesystem;
namespace
{
std::mutex activeMutex;
std::shared_ptr<const Workspace> active;

bool validText(std::string_view text)
{
    rapidjson::MemoryStream stream(text.data(), text.size());
    while (stream.Tell() < text.size())
    {
        unsigned code;
        if (!rapidjson::UTF8<>::Decode(stream, &code) || code < 32 || code == 127)
            return false;
    }
    return !text.empty();
}

bool validKey(std::string_view key)
{
    if (key == "/")
        return true;
    if (!key.starts_with('/') || !validText(key) || !vfs::Path::isNormalizedRelative(key.substr(1)))
        return false;
    while (!key.empty())
    {
        key.remove_prefix(1);
        const auto end = key.find('/');
        if (!vfs::Path::isPortableComponent(key.substr(0, end)))
            return false;
        if (end == key.npos)
            break;
        key.remove_prefix(end);
    }
    return true;
}

bool under(const fs::path& path, const fs::path& root)
{
    const auto relative = path.lexically_relative(root);
    return !relative.empty() && *relative.begin() != "..";
}

// A dangling link can appear absent to weakly_canonical. Inspect every existing
// component before allowing a missing tail, including for a new file.
enum class Entry
{
    Blocked,
    Missing,
    Existing
};

Entry inspect(const fs::path& root, const fs::path& path)
{
    std::error_code ec;
    if (fs::canonical(root, ec) != root || ec || !fs::is_directory(root, ec))
        return Entry::Blocked;
    auto cursor = root;
    for (const auto& part : path.lexically_relative(root))
    {
        if (part == ".")
            continue;
        if (part == "..")
            return Entry::Blocked;
        cursor /= part;
        const auto status = fs::symlink_status(cursor, ec);
        if (status.type() == fs::file_type::not_found && (!ec || ec == std::errc::no_such_file_or_directory))
            return Entry::Missing;
        if (ec || (!fs::is_directory(status) && !(cursor == path && fs::is_regular_file(status))))
            return Entry::Blocked;
#ifdef _WIN32
        // Directory junctions can be reported as ordinary directories.
        if (fs::canonical(cursor, ec) != cursor || ec)
            return Entry::Blocked;
#endif
    }
    return Entry::Existing;
}

fs::path candidate(const Mount& mount, const std::string& key)
{
    std::string_view relative;
    if (!vfs::Path::isUnder(key, mount.point, relative))
        return {};
    if (relative.empty())
        return mount.directory;
    return mount.directory / fs::u8path(relative.begin(), relative.end());
}
}  // namespace

std::shared_ptr<Workspace> Workspace::create(const fs::path& project, std::vector<Mount> mounts, std::string& error)
{
    error.clear();
    std::error_code ec;
    auto result = std::make_shared<Workspace>();
    result->m_project = fs::absolute(project, ec).lexically_normal();
    if (ec || project.filename().empty() || mounts.empty())
    {
        error = "Workspace requires a project file and at least one mount.";
        return {};
    }
    result->m_vfs = std::make_shared<::vfs::VirtualFileSystem>();
    std::unordered_set<std::string> ids;
    for (auto& mount : mounts)
    {
        if (!validText(mount.id) || mount.id.find_first_not_of(' ') == std::string::npos ||
            !ids.insert(mount.id).second || !validKey(mount.point) || mount.directory.empty() ||
            mount.directory.native().find(fs::path::value_type{}) != fs::path::string_type::npos)
        {
            error = "Invalid mount or duplicate ID: " + mount.id;
            return {};
        }
        const auto path = result->m_project.parent_path() / mount.directory;
        mount.directory = fs::canonical(path, ec);
        if (ec || !fs::is_directory(mount.directory, ec))
        {
            error = "Cannot access mount directory for " + mount.id + ": " + vfs::native::fromFsPath(path);
            return {};
        }
        for (const auto& previous : result->m_mounts)
        {
            if ((previous.point == mount.point && previous.directory == mount.directory) ||
                (previous.writable != mount.writable &&
                 (under(previous.directory, mount.directory) || under(mount.directory, previous.directory))))
            {
                error = "Duplicate mount or overlapping permissions: " + previous.id + " and " + mount.id;
                return {};
            }
        }
        vfs::MountOptions options;
        options.priority = -static_cast<int>(result->m_mounts.size());
        if (!mount.writable)
            options.flags = vfs::MountFlags::ReadOnly;
        vfs::NativeOptions native;
        native.followSymlinks = false;
        native.readOnly = !mount.writable;
        if (!result->m_vfs->mountNative(mount.point, vfs::native::fromFsPath(mount.directory), options, native))
        {
            error = "Cannot mount directory for " + mount.id;
            return {};
        }
        result->m_mounts.push_back(std::move(mount));
    }
    return result;
}

const std::vector<Mount>& Workspace::mounts() const
{
    return m_mounts;
}
const fs::path& Workspace::project() const
{
    return m_project;
}
vfs::VirtualFileSystem& Workspace::vfs() const
{
    return *m_vfs;
}

std::vector<Source> Workspace::sources(const std::string& key) const
{
    std::vector<Source> result;
    if (!validKey(key))
        return result;
    for (size_t i = 0; i < m_mounts.size(); ++i)
    {
        const auto& mount = m_mounts[i];
        auto path = candidate(mount, key);
        if (!path.empty() && inspect(mount.directory, path) == Entry::Existing)
            result.push_back({i, std::move(path), mount.writable});
    }
    return result;
}

DirectoryListing Workspace::listDirectory(const std::string& key) const
{
    DirectoryListing result;
    if (!validKey(key))
        return result;

    for (size_t i = 0; i < m_mounts.size(); ++i)
    {
        const auto& mount = m_mounts[i];
        std::string_view relative;
        if (vfs::Path::isUnder(mount.point, key, relative) && !relative.empty())
        {
            // A mount point directly below the key is a child whose source is the mount root itself.
            if (relative.find('/') == relative.npos && inspect(mount.directory, mount.directory) == Entry::Existing)
                result.children[std::string(relative)].push_back(
                    {{i, mount.directory, mount.writable}, EntryKind::Directory});
            continue;
        }

        auto directory = candidate(mount, key);
        if (directory.empty() || inspect(mount.directory, directory) != Entry::Existing)
            continue;
        result.sources.push_back({i, directory, mount.writable});

        // The parent passed inspect, so a child exists for sources() exactly when its own last
        // component would: a real directory or regular file with a portable name.
        std::error_code ec;
        if (!fs::is_directory(fs::symlink_status(directory, ec)) || ec)
            continue;
        for (fs::directory_iterator iterator(directory, ec), end; !ec && iterator != end; iterator.increment(ec))
        {
            const auto& entry = *iterator;
            std::error_code statusError;
            const auto status = entry.symlink_status(statusError);
            if (statusError)
                continue;
            EntryKind kind;
            if (fs::is_directory(status))
                kind = EntryKind::Directory;
            else if (fs::is_regular_file(status))
                kind = EntryKind::File;
            else
                continue;
#ifdef _WIN32
            // Directory junctions can be reported as ordinary directories.
            if (fs::canonical(entry.path(), statusError) != entry.path() || statusError)
                continue;
#endif
            const auto utf8 = entry.path().filename().generic_u8string();
            std::string name(reinterpret_cast<const char*>(utf8.data()), utf8.size());
            if (!validKey(vfs::Path::join(key, name)))
                continue;
            result.children[std::move(name)].push_back({{i, entry.path(), mount.writable}, kind});
        }
    }
    return result;
}

std::vector<Source> Workspace::targets(const std::string& key) const
{
    std::vector<Source> result;
    vfs::Stat stat;
    if (!validKey(key) || m_vfs->stat(key, stat) != vfs::Error::NOT_FOUND)
        return result;
    for (size_t i = 0; i < m_mounts.size(); ++i)
    {
        const auto& mount = m_mounts[i];
        if (!mount.writable)
            continue;
        auto path = candidate(mount, key);
        if (!path.empty() && inspect(mount.directory, path) == Entry::Missing)
            result.push_back({i, std::move(path), true});
    }
    return result;
}

std::string Workspace::keyFor(const fs::path& physical) const
{
    if (!physical.is_absolute())
        return {};
    for (const auto& mount : m_mounts)
    {
        if (!under(physical, mount.directory))
            continue;
        const auto relative = physical.lexically_relative(mount.directory);
        const auto utf8 = relative.generic_u8string();
        const std::string_view suffix(reinterpret_cast<const char*>(utf8.data()), utf8.size());
        const auto key = relative == "." ? mount.point : vfs::Path::join(mount.point, suffix);
        if (validKey(key) && inspect(mount.directory, physical) != Entry::Blocked)
            return key;
    }
    return {};
}

fs::path Workspace::resolve(const std::string& key) const
{
    if (!validKey(key))
        return {};
    const auto physical = vfs::native::toFsPath(m_vfs->realPath(key));
    for (const auto& mount : m_mounts)
    {
        if (!physical.empty() && candidate(mount, key) == physical &&
            inspect(mount.directory, physical) == Entry::Existing)
            return physical;
    }
    return {};
}

bool Workspace::canWrite(const fs::path& physical) const
{
    const auto key = keyFor(physical);
    if (key.empty())
        return false;
    for (const auto& mount : m_mounts)
    {
        if (!mount.writable || candidate(mount, key) != physical)
            continue;
        const auto state = inspect(mount.directory, physical);
        if (state == Entry::Existing)
            return true;
        vfs::Stat stat;
        return state == Entry::Missing && m_vfs->stat(key, stat) == vfs::Error::NOT_FOUND;
    }
    return false;
}

std::shared_ptr<const Workspace> current()
{
    std::lock_guard lock(activeMutex);
    return active;
}
void publish(std::shared_ptr<const Workspace> value)
{
    // Release the previous snapshot after unlocking; readers retain their own ownership.
    {
        std::lock_guard lock(activeMutex);
        active.swap(value);
    }
}
}  // namespace workspace
