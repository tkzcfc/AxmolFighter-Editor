#include "workspace/Workspace.h"

#include "3rd/vfs/native/NativeUtils.h"
#include "infrastructure/filesystem/AtomicFile.h"
#include "rapidjson/document.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"

#include <fstream>
#include <iterator>
#include <utility>

namespace workspace
{
namespace fs = std::filesystem;
namespace
{
constexpr auto localName = "Workspace.local.json";

bool stringField(const rapidjson::Value& entry, const char* name, std::string& result)
{
    const auto it = entry.FindMember(name);
    if (it == entry.MemberEnd() || !it->value.IsString())
        return false;
    result.assign(it->value.GetString(), it->value.GetStringLength());
    return !result.empty() && result.find('\0') == std::string::npos;
}

bool readMounts(const fs::path& file, std::vector<Mount>& mounts, std::string& error)
{
    const auto name = vfs::native::fromFsPath(file);
    std::error_code ec;
    if (!fs::is_regular_file(file, ec))
    {
        error = "Expected a workspace file: " + name;
        return false;
    }
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        error = "Cannot open workspace: " + name;
        return false;
    }
    const std::string bytes{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    rapidjson::Document doc;
    doc.Parse<rapidjson::kParseValidateEncodingFlag>(bytes.data(), bytes.size());
    if (bytes.find('\0') != std::string::npos || doc.HasParseError() || !doc.IsObject() || !doc.HasMember("mounts") ||
        !doc["mounts"].IsArray())
    {
        error = "Expected a workspace object with a mounts array in " + name;
        return false;
    }
    mounts.clear();
    for (const auto& entry : doc["mounts"].GetArray())
    {
        Mount mount;
        std::string directory;
        if (!entry.IsObject() || !stringField(entry, "id", mount.id) || !stringField(entry, "directory", directory) ||
            !stringField(entry, "point", mount.point) || !entry.HasMember("writable") || !entry["writable"].IsBool())
        {
            error = "Invalid mount at index " + std::to_string(mounts.size()) + " in " + name;
            return false;
        }
        mount.directory = fs::u8path(directory);
        mount.writable = entry["writable"].GetBool();
        mounts.push_back(std::move(mount));
    }
    return true;
}
}  // namespace

std::shared_ptr<Workspace> Workspace::load(const fs::path& project, bool local, std::string& error)
{
    std::vector<Mount> mounts;
    if (!readMounts(project, mounts, error))
        return {};
    if (local)
    {
        const auto file = project.parent_path() / localName;
        std::error_code ec;
        const auto status = fs::symlink_status(file, ec);
        if (ec && ec != std::errc::no_such_file_or_directory)
        {
            error = "Cannot inspect local workspace: " + ec.message();
            return {};
        }
        if (fs::exists(status) && !readMounts(file, mounts, error))
            return {};
    }
    return create(project, std::move(mounts), error);
}

bool Workspace::saveLocal(std::string& error) const
{
    rapidjson::StringBuffer buffer;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
    writer.StartObject();
    writer.Key("mounts");
    writer.StartArray();
    for (const auto& mount : m_mounts)
    {
        writer.StartObject();
        writer.Key("id");
        writer.String(mount.id.c_str());
        writer.Key("directory");
        writer.String(vfs::native::fromFsPath(mount.directory).c_str());
        writer.Key("point");
        writer.String(mount.point.c_str());
        writer.Key("writable");
        writer.Bool(mount.writable);
        writer.EndObject();
    }
    writer.EndArray();
    writer.EndObject();
    return editor::publishFile(m_project.parent_path() / localName, {buffer.GetString(), buffer.GetSize()},
                               editor::PublishMode::Replace, error);
}
}  // namespace workspace
