#include "documents/AniDocument.h"

#include "infrastructure/filesystem/AtomicFile.h"
#include "rapidjson/document.h"
#include "rapidjson/error/en.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace editor
{
namespace
{
using JsonValue  = rapidjson::Value;
using JsonWriter = rapidjson::PrettyWriter<rapidjson::StringBuffer>;

bool hasString(const JsonValue& object, const char* key)
{
    return object.IsObject() && object.HasMember(key) && object[key].IsString();
}

bool hasBool(const JsonValue& object, const char* key)
{
    return object.IsObject() && object.HasMember(key) && object[key].IsBool();
}

bool hasInt(const JsonValue& object, const char* key)
{
    return object.IsObject() && object.HasMember(key) && object[key].IsInt();
}

bool hasNumber(const JsonValue& object, const char* key)
{
    return object.IsObject() && object.HasMember(key) && object[key].IsNumber();
}

bool hasObject(const JsonValue& object, const char* key)
{
    return object.IsObject() && object.HasMember(key) && object[key].IsObject();
}

bool hasArray(const JsonValue& object, const char* key)
{
    return object.IsObject() && object.HasMember(key) && object[key].IsArray();
}

std::string stringValue(const JsonValue& object, const char* key)
{
    return object[key].GetString();
}

SceneVec2 readVec2(const JsonValue& value)
{
    return {value["x"].GetFloat(), value["y"].GetFloat()};
}

SceneColor readColor(const JsonValue& value)
{
    return {std::clamp(value["r"].GetFloat(), 0.0f, 1.0f), std::clamp(value["g"].GetFloat(), 0.0f, 1.0f),
            std::clamp(value["b"].GetFloat(), 0.0f, 1.0f), std::clamp(value["a"].GetFloat(), 0.0f, 1.0f)};
}

bool isVec2(const JsonValue& value)
{
    return value.IsObject() && hasNumber(value, "x") && hasNumber(value, "y");
}

bool isColor(const JsonValue& value)
{
    return value.IsObject() && hasNumber(value, "r") && hasNumber(value, "g") && hasNumber(value, "b") &&
           hasNumber(value, "a");
}

bool validPreviewVariableName(const std::string& name)
{
    return !name.empty() && name.find('{') == std::string::npos && name.find('}') == std::string::npos;
}

void writeString(JsonWriter& writer, const char* key, const std::string& value)
{
    writer.Key(key);
    writer.String(value.c_str());
}

void writeNumber(JsonWriter& writer, const char* key, float value, bool clampColor = false)
{
    writer.Key(key);
    // Keep invalid numbers visible to the document parser even for clamped color channels.
    if (!std::isfinite(value))
        writer.Null();
    else
        writer.Double(clampColor ? std::clamp(value, 0.0f, 1.0f) : value);
}

void writeVec2(JsonWriter& writer, const char* key, const SceneVec2& value)
{
    writer.Key(key);
    writer.StartObject();
    writeNumber(writer, "x", value.x);
    writeNumber(writer, "y", value.y);
    writer.EndObject();
}

void writeColor(JsonWriter& writer, const char* key, const SceneColor& value)
{
    writer.Key(key);
    writer.StartObject();
    writeNumber(writer, "r", value.r, true);
    writeNumber(writer, "g", value.g, true);
    writeNumber(writer, "b", value.b, true);
    writeNumber(writer, "a", value.a, true);
    writer.EndObject();
}
}  // namespace

bool AniDocument::open(const std::filesystem::path& path)
{
    m_lastError.clear();
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        m_lastError = "Failed to open animation file: " + pathText(path);
        return false;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    if (!loadFromJson(buffer.str()))
        return false;

    m_path           = path.lexically_normal();
    m_savedAnimation = m_animation;
    m_history.resetAfterLoad(m_animation);
    return true;
}

bool AniDocument::save()
{
    if (!requireWritable(m_path, m_lastError))
        return false;
    m_lastError.clear();
    if (m_path.empty())
    {
        m_lastError = "Animation document path is empty.";
        return false;
    }
    const std::string json = toJson();
    AniDocument validation;
    if (!validation.loadFromJson(json))
    {
        m_lastError = validation.lastError();
        return false;
    }
    if (!publishFile(m_path, json, PublishMode::Replace, m_lastError))
        return false;
    m_savedAnimation = m_animation;
    return true;
}

bool AniDocument::isDirty() const
{
    return m_animation != m_savedAnimation;
}
std::string AniDocument::getDisplayName() const
{
    return m_path.empty() ? "Untitled.ani" : pathText(m_path.filename());
}
const std::filesystem::path& AniDocument::path() const
{
    return m_path;
}
std::string AniDocument::lastError() const
{
    return m_lastError;
}
bool AniDocument::canUndo() const { return !isReadOnly() && m_history.canUndo(); }

bool AniDocument::undo() { return !isReadOnly() && m_history.undo(m_animation); }

bool AniDocument::canRedo() const { return !isReadOnly() && m_history.canRedo(); }

bool AniDocument::redo() { return !isReadOnly() && m_history.redo(m_animation); }

bool AniDocument::createDefaultFile(const std::filesystem::path& path, std::string& message)
{
    if (!requireWritable(path, message))
        return false;
    if (path.empty())
    {
        message = "Animation document path is empty.";
        return false;
    }
    AniDocument document;
    const std::string json = document.toJson();
    if (!document.loadFromJson(json))
    {
        message = document.lastError();
        return false;
    }
    if (!publishFile(path.lexically_normal(), json, PublishMode::CreateNew, message))
        return false;
    message = "Created animation file.";
    return true;
}

FrameAnimationData& AniDocument::animation()
{
    return m_animation;
}
const FrameAnimationData& AniDocument::animation() const
{
    return m_animation;
}

bool AniDocument::resolveTemplatePath(const std::string& templatePath,
                                      std::string& resolvedPath,
                                      std::string& error) const
{
    return resolveTemplatePath(templatePath, m_animation.previewVars, resolvedPath, error);
}

bool AniDocument::resolveTemplatePath(const std::string& templatePath,
                                      const AnimationPreviewVariables& variables,
                                      std::string& resolvedPath,
                                      std::string& error) const
{
    resolvedPath.clear();
    error.clear();
    if (templatePath.empty())
    {
        error = "Template image path is empty.";
        return false;
    }

    for (std::size_t index = 0; index < templatePath.size();)
    {
        const std::size_t open  = templatePath.find('{', index);
        const std::size_t close = templatePath.find('}', index);
        if (close != std::string::npos && (open == std::string::npos || close < open))
        {
            error = "Template image path contains an unmatched '}'.";
            return false;
        }
        if (open == std::string::npos)
        {
            resolvedPath.append(templatePath, index, std::string::npos);
            break;
        }

        resolvedPath.append(templatePath, index, open - index);
        const std::size_t end = templatePath.find('}', open + 1);
        if (end == std::string::npos)
        {
            error = "Template image path contains an unmatched '{'.";
            return false;
        }
        const std::string key = templatePath.substr(open + 1, end - open - 1);
        if (!validPreviewVariableName(key))
        {
            error = "Template variable name is invalid.";
            return false;
        }
        const auto it = variables.find(key);
        if (it == variables.end())
        {
            error = "Missing preview variable: " + key;
            return false;
        }
        resolvedPath += it->second;
        index = end + 1;
    }
    if (resolvedPath.empty())
    {
        error = "Resolved template image path is empty.";
        return false;
    }
    if (resolvedPath.find('{') != std::string::npos || resolvedPath.find('}') != std::string::npos)
    {
        error = "Resolved template image path still contains an unresolved placeholder.";
        return false;
    }
    return true;
}

bool AniDocument::duplicateFrame(std::size_t frameIndex)
{
    if (isReadOnly())
        return false;
    if (frameIndex >= m_animation.frames.size())
        return false;
    AnimationFrameData duplicate = m_animation.frames[frameIndex];
    m_animation.frames.insert(m_animation.frames.begin() + static_cast<std::ptrdiff_t>(frameIndex + 1),
                              std::move(duplicate));
    markDirty();
    return true;
}

bool AniDocument::beginEditTransaction() { return !isReadOnly() && m_history.beginEditTransaction(m_animation); }

void AniDocument::commitEditTransaction()
{
    if (isReadOnly())
        m_history.rejectEdit(m_animation);
    else
        m_history.commitEditTransaction(m_animation);
}

void AniDocument::cancelEditTransaction() { m_history.cancelEditTransaction(m_animation); }

void AniDocument::markDirty()
{
    if (isReadOnly())
        m_history.rejectEdit(m_animation);
    else
        m_history.markDirty(m_animation);
}

std::size_t AniDocument::revision() const { return m_history.revision(); }

const DocumentGenMeta& AniDocument::genMeta() const
{
    return m_genMeta;
}

bool AniDocument::loadFromJson(const std::string& json)
{
    rapidjson::Document root;
    root.Parse<kDocumentJsonParseFlags>(json.c_str());
    if (root.HasParseError())
    {
        m_lastError = std::string("Invalid animation JSON: ") + rapidjson::GetParseError_En(root.GetParseError());
        return false;
    }
    if (!root.IsObject())
    {
        m_lastError = "Animation root must be an object.";
        return false;
    }
    if (!hasInt(root, "version") || root["version"].GetInt() != FrameAnimationData::kCurrentVersion)
    {
        const int version = hasInt(root, "version") ? root["version"].GetInt() : -1;
        m_lastError       = "Unsupported animation version: " + std::to_string(version);
        return false;
    }
    if (!hasBool(root, "loop") || !hasArray(root, "frames"))
    {
        m_lastError = "Animation root is missing required V1 fields.";
        return false;
    }
    // Migrated empty previewVars was sometimes written as [] because Lua `{}` is ambiguous.
    if (hasObject(root, "previewVars"))
    {
        // ok
    }
    else if (hasArray(root, "previewVars") && root["previewVars"].Empty())
    {
        // treat empty array as empty object
    }
    else
    {
        m_lastError = "Animation root is missing required V1 fields.";
        return false;
    }

    FrameAnimationData parsed;
    parsed.loop = root["loop"].GetBool();
    if (root["previewVars"].IsObject())
    {
        for (auto it = root["previewVars"].MemberBegin(); it != root["previewVars"].MemberEnd(); ++it)
        {
            if (!it->name.IsString() || !it->value.IsString())
            {
                m_lastError = "Preview variables must contain string keys and values.";
                return false;
            }
            const std::string key = it->name.GetString();
            if (!validPreviewVariableName(key))
            {
                m_lastError = "Preview variable name is invalid: " + key;
                return false;
            }
            parsed.previewVars[key] = it->value.GetString();
        }
    }
    for (const JsonValue& value : root["frames"].GetArray())
    {
        if (!value.IsObject() || !hasString(value, "sourceType") || !hasInt(value, "delay") ||
            value["delay"].GetInt() < 1 || !hasObject(value, "transform"))
        {
            m_lastError = "Animation frame is missing required V1 fields.";
            return false;
        }

        AnimationFrameData frame;
        const std::string sourceType = stringValue(value, "sourceType");
        if (sourceType == "Texture")
        {
            if (!hasString(value, "path") || stringValue(value, "path").empty())
            {
                m_lastError = "Texture animation frame path is empty.";
                return false;
            }
            frame.path = stringValue(value, "path");
        }
        else if (sourceType == "SpriteFrame")
        {
            if (!hasString(value, "atlasPath") || !hasString(value, "frameName") ||
                stringValue(value, "atlasPath").empty() || stringValue(value, "frameName").empty())
            {
                m_lastError = "SpriteFrame animation frame source is incomplete.";
                return false;
            }
            frame.sourceType = AnimationFrameSourceType::SpriteFrame;
            frame.atlasPath  = stringValue(value, "atlasPath");
            frame.frameName  = stringValue(value, "frameName");
        }
        else if (sourceType == "Template")
        {
            if (!hasString(value, "image") || stringValue(value, "image").empty())
            {
                m_lastError = "Template animation frame image path is empty.";
                return false;
            }
            frame.sourceType   = AnimationFrameSourceType::Template;
            frame.templatePath = stringValue(value, "image");
        }
        else
        {
            m_lastError = "Unknown animation frame source type: " + sourceType;
            return false;
        }
        frame.delayMs = value["delay"].GetInt();

        const JsonValue& transform = value["transform"];
        if (!hasObject(transform, "offset") || !isVec2(transform["offset"]) || !hasObject(transform, "scale") ||
            !isVec2(transform["scale"]) || !hasNumber(transform, "rotation") || !hasObject(transform, "color") ||
            !isColor(transform["color"]))
        {
            m_lastError = "Animation frame transform is missing required fields.";
            return false;
        }
        if (hasObject(transform, "anchor") && !isVec2(transform["anchor"]))
        {
            m_lastError = "Animation frame transform.anchor must be a vec2.";
            return false;
        }
        frame.offset   = readVec2(transform["offset"]);
        frame.anchor   = hasObject(transform, "anchor") ? readVec2(transform["anchor"]) : SceneVec2{0.5f, 0.5f};
        frame.scale    = readVec2(transform["scale"]);
        frame.rotation = transform["rotation"].GetFloat();
        frame.color    = readColor(transform["color"]);

        parsed.frames.push_back(std::move(frame));
    }

    m_animation = std::move(parsed);
    m_genMeta.readFrom(root);
    return true;
}

std::string AniDocument::toJson() const
{
    rapidjson::StringBuffer buffer;
    JsonWriter writer(buffer);
    writer.StartObject();
    writer.Key("version");
    writer.Int(FrameAnimationData::kCurrentVersion);
    writer.Key("loop");
    writer.Bool(m_animation.loop);
    writer.Key("previewVars");
    writer.StartObject();
    for (const auto& [key, value] : m_animation.previewVars)
        writeString(writer, key.c_str(), value);
    writer.EndObject();
    writer.Key("frames");
    writer.StartArray();
    for (const AnimationFrameData& frame : m_animation.frames)
    {
        writer.StartObject();
        if (frame.sourceType == AnimationFrameSourceType::SpriteFrame)
        {
            writeString(writer, "sourceType", "SpriteFrame");
            writeString(writer, "atlasPath", frame.atlasPath);
            writeString(writer, "frameName", frame.frameName);
        }
        else if (frame.sourceType == AnimationFrameSourceType::Template)
        {
            writeString(writer, "sourceType", "Template");
            writeString(writer, "image", frame.templatePath);
        }
        else
        {
            writeString(writer, "sourceType", "Texture");
            writeString(writer, "path", frame.path);
        }
        writer.Key("delay");
        writer.Int(std::max(1, frame.delayMs));
        writer.Key("transform");
        writer.StartObject();
        writeVec2(writer, "offset", frame.offset);
        writeVec2(writer, "anchor", frame.anchor);
        writeVec2(writer, "scale", frame.scale);
        writeNumber(writer, "rotation", frame.rotation);
        writeColor(writer, "color", frame.color);
        writer.EndObject();
        writer.EndObject();
    }
    writer.EndArray();
    m_genMeta.writeTo(writer);
    writer.EndObject();
    return buffer.GetString();
}
}  // namespace editor
