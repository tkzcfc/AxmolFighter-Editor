#include "infrastructure/filesystem/AtomicFile.h"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace editor
{
namespace
{
namespace fs = std::filesystem;

#ifdef _WIN32
std::error_code commit(const fs::path& temp, const fs::path& file, PublishMode mode)
{
    DWORD flags = MOVEFILE_WRITE_THROUGH;
    if (mode == PublishMode::Replace)
    {
        const DWORD attributes = GetFileAttributesW(file.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES)
        {
            const DWORD code = GetLastError();
            if (code != ERROR_FILE_NOT_FOUND)
                return {static_cast<int>(code), std::system_category()};
        }
        else
        {
            if (attributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY))
                return std::make_error_code(std::errc::permission_denied);
            flags |= MOVEFILE_REPLACE_EXISTING;
        }
    }
    if (!MoveFileExW(temp.c_str(), file.c_str(), flags))
        return {static_cast<int>(GetLastError()), std::system_category()};
    return {};
}
#else
std::error_code inspectTarget(const fs::path& file, struct stat& target)
{
    if (::lstat(file.c_str(), &target) != 0)
    {
        if (errno != ENOENT)
            return {errno, std::generic_category()};
        target = {};
        return {};
    }
    // Directory write access alone permits rename over a read-only file.
    if (!S_ISREG(target.st_mode) || !(target.st_mode & (S_IWUSR | S_IWGRP | S_IWOTH)))
        return std::make_error_code(std::errc::permission_denied);
    if (::access(file.c_str(), W_OK) != 0)
        return {errno, std::generic_category()};
    return {};
}
#endif
}  // namespace

bool publishFile(const fs::path& file, std::string_view bytes, PublishMode mode, std::string& error)
{
    error.clear();
#ifndef _WIN32
    struct stat target{};
    if (mode == PublishMode::Replace)
    {
        if (auto ec = inspectTarget(file, target))
        {
            error = "Cannot replace file: " + ec.message();
            return false;
        }
    }
    const bool existing = S_ISREG(target.st_mode);
#endif

    fs::path temp = file;
    temp += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
#ifdef _WIN32
    auto* stream = _wfopen(temp.c_str(), L"wbx");
#else
    // Keep replacement contents private until the original mode can be restored.
    const int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_EXCL, existing ? 0600 : 0666);
    auto* stream = fd < 0 ? nullptr : ::fdopen(fd, "wb");
    if (!stream && fd >= 0)
    {
        ::close(fd);
        ::unlink(temp.c_str());
    }
#endif
    if (!stream)
    {
        error = "Cannot create temporary file.";
        return false;
    }

    const bool written = bytes.empty() || std::fwrite(bytes.data(), 1, bytes.size(), stream) == bytes.size();
    if (!written || std::fflush(stream) != 0 || std::ferror(stream))
        error = "Cannot write temporary file.";
#ifndef _WIN32
    if (error.empty() && existing && ::fchmod(fd, target.st_mode & 07777) != 0)
        error = "Cannot preserve file permissions.";
#endif
    if (std::fclose(stream) != 0 && error.empty())
        error = "Cannot close temporary file.";

    std::error_code ec;
    if (error.empty())
    {
#ifdef _WIN32
        ec = commit(temp, file, mode);
#else
        if (existing)
        {
            struct stat current{};
            ec = inspectTarget(file, current);
            if (!ec && (target.st_dev != current.st_dev || target.st_ino != current.st_ino ||
                        target.st_mode != current.st_mode))
                ec = std::make_error_code(std::errc::device_or_resource_busy);
            if (!ec)
                fs::rename(temp, file, ec);
        }
        else
        {
            // A competing creator must win even if the destination was absent at inspection.
            fs::create_hard_link(temp, file, ec);
            if (!ec)
            {
                fs::remove(temp, ec);
                return true;
            }
        }
#endif
        if (!ec)
            return true;
        error = "Cannot publish file: " + ec.message();
    }
    fs::remove(temp, ec);
    if (ec)
        error += " Cannot remove temporary file: " + ec.message();
    return false;
}
}  // namespace editor
