#pragma once
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace vfs { class VirtualFileSystem; }
namespace workspace
{
struct Mount
{
    std::string id;
    std::filesystem::path directory;
    std::string point;
    bool writable = false;
};
struct Source
{
    size_t index;
    std::filesystem::path path;
    bool writable;
};
enum class EntryKind
{
    File,
    Directory
};
struct ChildSource
{
    Source source;
    EntryKind kind;
};
// One directory key resolved against every mount at once. Each child list equals what
// sources() returns for that child's key, so callers need no per-child inspection.
struct DirectoryListing
{
    std::vector<Source> sources;
    std::unordered_map<std::string, std::vector<ChildSource>> children;
};
class Workspace
{
public:
    static std::shared_ptr<Workspace> load(const std::filesystem::path& project, bool local, std::string& error);
    static std::shared_ptr<Workspace> create(const std::filesystem::path& project, std::vector<Mount> mounts, std::string& error);
    bool saveLocal(std::string& error) const;
    const std::vector<Mount>& mounts() const;
    const std::filesystem::path& project() const;
    vfs::VirtualFileSystem& vfs() const;
    std::vector<Source> sources(const std::string& key) const;
    DirectoryListing listDirectory(const std::string& key) const;
    std::vector<Source> targets(const std::string& key) const;
    std::string keyFor(const std::filesystem::path& physical) const;
    std::filesystem::path resolve(const std::string& key) const;
    bool canWrite(const std::filesystem::path& physical) const;
private:
    std::filesystem::path m_project;
    std::vector<Mount> m_mounts;
    std::shared_ptr<vfs::VirtualFileSystem> m_vfs;
};
std::shared_ptr<const Workspace> current();
void publish(std::shared_ptr<const Workspace> value);
}
