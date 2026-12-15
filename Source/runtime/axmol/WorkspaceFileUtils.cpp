#include "runtime/axmol/WorkspaceFileUtils.h"

#include "2d/SpriteFrameCache.h"
#include "base/Director.h"
#include "core/ProjectSettings.h"
#include "platform/FileUtils.h"
#include "renderer/TextureCache.h"
#include "workspace/Workspace.h"

#include <vfs/Path.h>
#include <vfs/VirtualFileSystem.h>

#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
#    include "platform/win32/FileUtils-win32.h"
#elif AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
#    include "platform/linux/FileUtils-linux.h"
#else
#    include "platform/apple/FileUtils-apple.h"
#endif

#include <filesystem>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace editor
{
namespace
{
namespace fs = std::filesystem;
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
using NativeFiles = ax::FileUtilsWin32;
#elif AX_TARGET_PLATFORM == AX_PLATFORM_LINUX
using NativeFiles = ax::FileUtilsLinux;
#else
using NativeFiles = ax::FileUtilsApple;
#endif

std::string utf8(const fs::path& path)
{
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

std::string virtualKey(std::string_view path)
{
    std::string result;
    if (path.empty() || fs::u8path(path).has_root_name() || vfs::Path::normalize(path, result) != vfs::Error::OK)
        return {};
    return result;
}

void listVirtual(const workspace::Workspace& snapshot, const std::string& key, std::vector<std::string>& files,
                 bool recursive)
{
    for (const auto& entry : snapshot.vfs().list(key))
    {
        const auto child = vfs::Path::join(key, entry.name);
        const bool directory = entry.type == vfs::FileType::DIR;
        files.push_back(directory ? child + '/' : child);
        if (directory && recursive)
            listVirtual(snapshot, child, files, true);
    }
}

// Keep the platform implementation for native search paths, shader lookup and UserDefault.
class WorkspaceFileUtils final : public NativeFiles
{
public:
    std::string fullPathForFilename(std::string_view path) const override { return resolve(path, false); }
    std::string fullPathForDirectory(std::string_view path) const override { return resolve(path, true); }

    bool isFileExist(std::string_view path) const override
    {
        const auto resolved = fullPathForFilename(path);
        return !resolved.empty() && NativeFiles::isFileExist(resolved);
    }

    bool isDirectoryExist(std::string_view path) const override
    {
        const auto key = virtualKey(path);
        if (!key.empty() && workspace::current()->vfs().isDir(key))
            return true;
        const auto resolved = fullPathForDirectory(path);
        return !resolved.empty() && NativeFiles::isDirectoryExist(resolved);
    }

    int64_t getFileSize(std::string_view path) const override
    {
        const auto resolved = fullPathForFilename(path);
        return resolved.empty() ? -1 : NativeFiles::getFileSize(resolved);
    }

    std::unique_ptr<ax::IFileStream> openFileStream(std::string_view path, ax::IFileStream::Mode mode) const override
    {
        const auto resolved = mode == ax::IFileStream::Mode::READ ? fullPathForFilename(path)
                                                                 : writable(*workspace::current(), path);
        return resolved.empty() ? nullptr : NativeFiles::openFileStream(resolved, mode);
    }

    std::vector<std::string> listFiles(std::string_view path) const override
    {
        const auto snapshot = workspace::current();
        const auto key = virtualKey(path);
        if (key.empty() || !snapshot->vfs().isDir(key))
            return NativeFiles::listFiles(path);
        std::vector<std::string> result;
        listVirtual(*snapshot, key, result, false);
        return result;
    }

    void listFilesRecursively(std::string_view path, std::vector<std::string>* files) const override
    {
        const auto snapshot = workspace::current();
        const auto key = virtualKey(path);
        if (key.empty() || !snapshot->vfs().isDir(key))
            NativeFiles::listFilesRecursively(path, files);
        else
            listVirtual(*snapshot, key, *files, true);
    }

    bool createDirectories(std::string_view path) const override
    {
        const auto target = writable(*workspace::current(), path);
        return !target.empty() && NativeFiles::createDirectories(target);
    }

    bool removeDirectory(std::string_view path) const override
    {
        const auto target = writable(*workspace::current(), path);
        std::error_code ec;
        // Never recursively delete a tree that might include other mounts.
        return !target.empty() && fs::is_directory(fs::u8path(target), ec) && fs::remove(fs::u8path(target), ec);
    }

    bool removeFile(std::string_view path) const override
    {
        const auto target = writable(*workspace::current(), path);
        return !target.empty() && NativeFiles::removeFile(target);
    }

    bool renameFile(std::string_view from, std::string_view to) const override
    {
        const auto snapshot = workspace::current();
        const auto source = writable(*snapshot, from);
        const auto target = writable(*snapshot, to);
        std::error_code ec;
        if (source.empty() || target.empty() || !fs::is_regular_file(fs::u8path(source), ec))
            return false;
        fs::rename(fs::u8path(source), fs::u8path(target), ec);
        return !ec;
    }

    bool renameFile(std::string_view directory, std::string_view from, std::string_view to) const override
    {
        const auto parent = fs::u8path(directory);
        return renameFile(utf8(parent / fs::u8path(from)), utf8(parent / fs::u8path(to)));
    }

private:
    std::string resolve(std::string_view path, bool directory) const
    {
        if (path.empty() || path.find('\0') != std::string_view::npos)
            return {};
        const auto snapshot = workspace::current();
        const auto key = virtualKey(path);
        if (key.empty())
            return fs::u8path(path).is_absolute() ? std::string(path) : std::string{};

        // Relative editor assets (including fonts and compiled shaders) retain native precedence.
        if (!isAbsolutePath(path))
        {
            const auto relative = std::string_view(key).substr(1);
            const auto native = directory ? NativeFiles::fullPathForDirectory(relative)
                                          : NativeFiles::fullPathForFilename(relative);
            if (!native.empty())
                return native;
        }
        if (directory ? snapshot->vfs().isDir(key) : snapshot->vfs().isFile(key))
            return utf8(snapshot->resolve(key));
        return fs::u8path(path).is_absolute() ? std::string(path) : std::string{};
    }

    std::string writable(const workspace::Workspace& snapshot, std::string_view path) const
    {
        if (path.empty() || path.find('\0') != std::string_view::npos)
            return {};
        const auto physical = fs::u8path(path);
        if (physical.is_absolute())
        {
            for (const auto& mount : snapshot.mounts())
                if (physical.lexically_normal() == mount.directory)
                    return {};
            if (snapshot.canWrite(physical))
                return utf8(physical);
            if (!snapshot.keyFor(physical).empty())
                return {};
            std::error_code ec;
            const auto canonical = fs::weakly_canonical(physical, ec);
            if (ec || !snapshot.keyFor(canonical).empty())
                return {};
            const auto relative = fs::relative(canonical, fs::u8path(getWritablePath()), ec);
            if (!ec && !relative.empty() && relative != "." && *relative.begin() != "..")
                return utf8(physical);
        }

        // VFS copy-up would silently redirect an edit to a different source.
        const auto key = virtualKey(path);
        if (key.empty() || key == "/")
            return {};
        const auto existing = snapshot.sources(key);
        if (!existing.empty())
        {
            const auto& source = existing.front();
            if (!source.writable || source.path == snapshot.mounts()[source.index].directory ||
                !snapshot.canWrite(source.path))
                return {};
            return utf8(source.path);
        }
        const auto targets = snapshot.targets(key);
        if (targets.size() != 1 || !snapshot.canWrite(targets.front().path))
            return {};
        return utf8(targets.front().path);
    }
};
}  // namespace

bool validateWorkspaceRoot(const workspace::Workspace& snapshot, std::string& error)
{
    if (!ProjectSettings::anchorFor(snapshot).empty())
        return true;
    error = "The editor requires a physical mount at /.";
    return false;
}

bool installWorkspaceFileUtils(std::string& error)
{
    auto snapshot = workspace::Workspace::load(fs::u8path(EDITOR_WORKSPACE_FILE), true, error);
    if (!snapshot || !validateWorkspaceRoot(*snapshot, error))
        return false;
    auto files = std::make_unique<WorkspaceFileUtils>();
    if (!files->init())
    {
        error = "Could not initialize native file services.";
        return false;
    }
    workspace::publish(std::move(snapshot));
    ax::FileUtils::setDelegate(files.release());
    return true;
}

void clearWorkspaceCaches()
{
    ax::FileUtils::getInstance()->purgeCachedEntries();
    ax::SpriteFrameCache::getInstance()->removeSpriteFrames();
    ax::Director::getInstance()->getTextureCache()->removeAllTextures();
}
}  // namespace editor
