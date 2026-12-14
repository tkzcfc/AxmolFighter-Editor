#include "documents/BehaviorTreeDocument.h"

#include "AiTreeCompile.h"
#include "rapidjson/document.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <set>

#ifdef _WIN32
#include <windows.h>
#endif

namespace editor
{
namespace
{
namespace fs = std::filesystem;
constexpr unsigned kParseFlags = rapidjson::kParseIterativeFlag | rapidjson::kParseValidateEncodingFlag |
                                 rapidjson::kParseFullPrecisionFlag;

bool readSource(const fs::path& file, std::string& json)
{
    std::ifstream input(file, std::ios::binary);
    std::getline(input, json, '\0');
    return input.eof() && !input.bad();
}

bool readObject(const fs::path& file, rapidjson::Document& root)
{
    std::string json;
    return readSource(file, json) && root.Parse<kParseFlags>(json.data(), json.size()).IsObject();
}

// The compiler checks the original fields before we project them into editable source records.
bool decode(const std::string& json, BehaviorTreeData& data, std::string& error)
{
    rapidjson::Document root;
    root.Parse<kParseFlags>(json.data(), json.size());
    if (root.HasParseError())
    {
        error = "Cannot parse behavior tree JSON.";
        return false;
    }
    data.id = root["id"].GetInt();
    data.rootId = root["rootId"].GetInt();
    if (root.HasMember("name"))
        data.name = root["name"].GetString();
    for (const auto& source : root["nodes"].GetArray())
    {
        auto& node = data.nodes.emplace_back();
        node.id = source["id"].GetInt();
        node.kind = source["kind"].GetString();
        if (source.HasMember("children"))
            for (const auto& child : source["children"].GetArray())
                node.children.push_back(child.GetInt());
        if (source.HasMember("treeId"))
            node.treeId = source["treeId"].GetInt();
        if (source.HasMember("negate"))
            node.negate = source["negate"].GetBool();
        if (source.HasMember("cooldownMs"))
            node.cooldownMs = source["cooldownMs"].GetInt();
        if (source.HasMember("value"))
        {
            if (source["value"].IsString())
                node.action = source["value"].GetString();
            else
                node.value = source["value"].GetInt();
        }
        if (!source.HasMember("editor"))
            continue;
        const auto& metadata = source["editor"];
        if (metadata.HasMember("comment"))
            node.comment = metadata["comment"].GetString();
        if (metadata.HasMember("x"))
        {
            const double x = metadata["x"].GetDouble();
            const double y = metadata["y"].GetDouble();
            constexpr double limit = (std::numeric_limits<float>::max)();
            if (std::abs(x) > limit || std::abs(y) > limit || (x != 0 && static_cast<float>(x) == 0) ||
                (y != 0 && static_cast<float>(y) == 0))
            {
                error = "Editor position exceeds float range at node " + std::to_string(node.id);
                return false;
            }
            node.positioned = true;
            node.x = static_cast<float>(x);
            node.y = static_cast<float>(y);
        }
    }
    return true;
}

std::string encode(const BehaviorTreeData& data, std::string& json)
{
    rapidjson::StringBuffer buffer;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
    writer.SetIndent(' ', 2);
    auto text = [&](const char* key, const std::string& value) {
        writer.Key(key);
        writer.String(value.data(), static_cast<rapidjson::SizeType>(value.size()));
    };
    auto number = [&](const char* key, int value) {
        writer.Key(key);
        writer.Int(value);
    };
    writer.StartObject();
    number("version", 1);
    number("id", data.id);
    if (!data.name.empty())
        text("name", data.name);
    number("rootId", data.rootId);
    writer.Key("nodes");
    writer.StartArray();
    for (const auto& node : data.nodes)
    {
        writer.StartObject();
        number("id", node.id);
        text("kind", node.kind);
        if (!node.children.empty())
        {
            writer.Key("children");
            writer.StartArray();
            for (int id : node.children)
                writer.Int(id);
            writer.EndArray();
        }
        if (node.treeId != 0 || node.kind == "SubTree")
            number("treeId", node.treeId);
        if (node.negate)
        {
            writer.Key("negate");
            writer.Bool(true);
        }
        if (node.cooldownMs != 0)
            number("cooldownMs", node.cooldownMs);
        if (!node.action.empty() && node.value != 0)
            return "Conflicting action and numeric value at node " + std::to_string(node.id);
        if (!node.action.empty())
            text("value", node.action);
        else if (node.value != 0 || std::ranges::any_of(mugen::conf::battle::kAiNodeDescriptors, [&](const auto& d) {
                     return d.name == node.kind && d.parameter == mugen::conf::battle::AiNodeParameter::Percent;
                 }))
            number("value", node.value);
        if (!node.positioned && (node.x != 0 || node.y != 0))
            return "Missing position flag at node " + std::to_string(node.id);
        if (node.positioned || !node.comment.empty())
        {
            writer.Key("editor");
            writer.StartObject();
            if (!node.comment.empty())
                text("comment", node.comment);
            if (node.positioned)
            {
                if (!std::isfinite(node.x) || !std::isfinite(node.y))
                    return "Invalid editor position at node " + std::to_string(node.id);
                writer.Key("x");
                writer.Double(node.x);
                writer.Key("y");
                writer.Double(node.y);
            }
            writer.EndObject();
        }
        writer.EndObject();
    }
    writer.EndArray();
    writer.EndObject();
    json.assign(buffer.GetString(), buffer.GetSize());
    json.push_back('\n');
    return {};
}

bool publish(const fs::path& file, const std::string& bytes, bool replace, std::string& error)
{
    fs::path temp = file;
    temp += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
#ifdef _WIN32
    auto* stream = _wfopen(temp.c_str(), L"wbx");
#else
    auto* stream = std::fopen(temp.c_str(), "wbx");
#endif
    if (!stream)
    {
        error = "Cannot create temporary behavior tree file.";
        return false;
    }
    const bool written = std::fwrite(bytes.data(), 1, bytes.size(), stream) == bytes.size();
    const bool closed = std::fclose(stream) == 0;
    std::error_code ec;
    if (written && closed)
    {
#ifdef _WIN32
        if (MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)))
            return true;
        ec = std::error_code(GetLastError(), std::system_category());
#else
        if (replace)
            fs::rename(temp, file, ec);
        else
            fs::create_hard_link(temp, file, ec); // Exclusive publication even if another creator raced us.
        if (!ec)
        {
            if (!replace)
                fs::remove(temp, ec);
            return true;
        }
#endif
        error = "Cannot publish behavior tree file: " + ec.message();
    }
    else
        error = "Cannot write temporary behavior tree file.";
    fs::remove(temp, ec);
    return false;
}
}  // namespace

bool BehaviorTreeDocument::recognizes(const fs::path& path)
{
    if (path.extension() != ".json")
        return false;
    if (path.lexically_normal().parent_path().filename() == "ai_trees")
        return true;
    rapidjson::Document root;
    return readObject(path, root) && root.HasMember("rootId") && root.HasMember("nodes");
}

bool BehaviorTreeDocument::open(const fs::path& path)
{
    m_lastError.clear();
    std::string json;
    if (!readSource(path, json))
    {
        m_lastError = "Cannot read behavior tree JSON or file contains a raw NUL.";
        return false;
    }
    BehaviorTreeData parsed;
    if (!mugen::validateAiTreeSource(path, json, m_lastError) || !decode(json, parsed, m_lastError))
        return false;
    m_path = path.lexically_normal();
    m_data = std::move(parsed);
    m_savedData = m_data;
    m_history.resetAfterLoad(m_data);
    m_validatedRevision = revision();
    m_validationError.clear();
    return true;
}

std::string BehaviorTreeDocument::validatedJson(std::string& json) const
{
    std::string error = encode(m_data, json);
    if (!error.empty())
        return error;
    if (!mugen::validateAiTreeSource(m_path, json, error))
        return error.empty() ? "Invalid behavior tree." : error;
    return {};
}

std::string BehaviorTreeDocument::validate() const
{
    if (m_validatedRevision != revision())
    {
        std::string json;
        m_validationError = validatedJson(json);
        m_validatedRevision = revision();
    }
    return m_validationError;
}

bool BehaviorTreeDocument::save()
{
    if (m_path.empty())
    {
        m_lastError = "Behavior tree document path is empty.";
        return false;
    }
    // Sibling trees can change without changing the local edit revision.
    std::string json;
    m_validationError = validatedJson(json);
    m_validatedRevision = revision();
    m_lastError = m_validationError;
    if (!m_lastError.empty() || !publish(m_path, json, true, m_lastError))
        return false;
    m_savedData = m_data;
    return true;
}

bool BehaviorTreeDocument::createDefaultFile(const fs::path& path, std::string& message)
{
    std::set<int> used;
    std::error_code ec;
    const auto directory = path.has_parent_path() ? path.parent_path() : fs::path(".");
    for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec))
    {
        if (it->path().extension() != ".json")
            continue;
        const bool regular = it->is_regular_file(ec);
        if (ec)
            break;
        if (!regular)
            continue;
        rapidjson::Document root;
        if (readObject(it->path(), root) && root.HasMember("id") && root["id"].IsInt())
            used.insert(root["id"].GetInt());
    }
    if (ec)
    {
        message = "Cannot scan behavior tree directory: " + ec.message();
        return false;
    }
    int id = 1;
    while (used.contains(id))
    {
        if (id == (std::numeric_limits<int>::max)())
        {
            message = "No available behavior tree ID.";
            return false;
        }
        ++id;
    }
    BehaviorTreeDocument document;
    document.m_path = path.lexically_normal();
    document.m_data = {id, {}, 1, {{1, "Selector", {2}}, {2, "Sequence", {3}}, {3, "Idle"}}};
    std::string json;
    message = document.validatedJson(json);
    if (!message.empty() || !publish(document.m_path, json, false, message))
        return false;
    message = "Created behavior tree file.";
    return true;
}

bool BehaviorTreeDocument::isDirty() const { return m_data != m_savedData; }
std::string BehaviorTreeDocument::getDisplayName() const
{
    return m_path.empty() ? "Untitled.json" : m_path.filename().generic_string();
}
const fs::path& BehaviorTreeDocument::path() const { return m_path; }
std::string BehaviorTreeDocument::lastError() const { return m_lastError; }
bool BehaviorTreeDocument::canUndo() const { return m_history.canUndo(); }
bool BehaviorTreeDocument::undo() { return m_history.undo(m_data); }
bool BehaviorTreeDocument::canRedo() const { return m_history.canRedo(); }
bool BehaviorTreeDocument::redo() { return m_history.redo(m_data); }
BehaviorTreeData& BehaviorTreeDocument::data() { return m_data; }
const BehaviorTreeData& BehaviorTreeDocument::data() const { return m_data; }
bool BehaviorTreeDocument::beginEditTransaction() { return m_history.beginEditTransaction(m_data); }
void BehaviorTreeDocument::commitEditTransaction() { m_history.commitEditTransaction(m_data); }
void BehaviorTreeDocument::cancelEditTransaction() { m_history.cancelEditTransaction(m_data); }
void BehaviorTreeDocument::markDirty() { m_history.markDirty(m_data); }
std::size_t BehaviorTreeDocument::revision() const { return m_history.revision(); }
}  // namespace editor
