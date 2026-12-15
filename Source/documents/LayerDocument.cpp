#include "documents/LayerDocument.h"

#include "core/EditorPreferencesService.h"
#include "infrastructure/filesystem/AtomicFile.h"
#include "infrastructure/serialization/SceneJson.h"
#include "rapidjson/document.h"
#include "rapidjson/error/en.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>

namespace editor
{
namespace
{
using JsonValue = rapidjson::Value;
constexpr unsigned kSnapshotParseFlags = kDocumentJsonParseFlags | rapidjson::kParseNanAndInfFlag;

LayerShape defaultShape(const std::string& type)
{
    LayerShape shape;
    shape.type = type;
    shape.name = type;
    if (type == "Circle")
    {
        shape.radius = 50.0f;
        shape.segments = 32;
        shape.size = {100.0f, 100.0f};
    }
    else if (type == "Polygon")
    {
        shape.points = {{-50.0f, -40.0f}, {50.0f, -40.0f}, {0.0f, 50.0f}};
        shape.size = {100.0f, 100.0f};
    }
    else
    {
        shape.type = "Rectangle";
        shape.name = "Rectangle";
        shape.size = {100.0f, 100.0f};
    }
    return shape;
}

LayerShape parseShape(const JsonValue& value)
{
    LayerShape shape = defaultShape(scene_json::stringOr(value, "type", "Rectangle"));
    if (!value.IsObject())
        return shape;

    shape.id = scene_json::stringOr(value, "id", shape.id);
    shape.type = scene_json::stringOr(value, "type", shape.type);
    shape.name = scene_json::stringOr(value, "name", shape.name);
    shape.visible = scene_json::boolOr(value, "visible", shape.visible);
    shape.locked = scene_json::boolOr(value, "locked", shape.locked);
    shape.position = scene_json::vec2Or(value, "position", shape.position);
    shape.rotation = scene_json::numberOr(value, "rotation", shape.rotation);
    shape.color = scene_json::colorOr(value, "color", shape.color);
    shape.strokeColor = scene_json::colorOr(value, "strokeColor", shape.strokeColor);
    shape.opacity = std::clamp(scene_json::intOr(value, "opacity", shape.opacity), 0, 255);
    shape.size = scene_json::sizeOr(value, "size", shape.size);
    shape.radius = scene_json::numberOr(value, "radius", shape.radius);
    shape.segments = std::clamp(scene_json::intOr(value, "segments", shape.segments), 3, 256);
    if (value.HasMember("points") && value["points"].IsArray())
    {
        shape.points.clear();
        for (const JsonValue& pointValue : value["points"].GetArray())
            shape.points.push_back(scene_json::vec2ValueOr(pointValue, {}));
    }
    if (shape.points.empty() && shape.type == "Polygon")
        shape.points = defaultShape("Polygon").points;

    shape.properties.clear();
    if (value.HasMember("properties") && value["properties"].IsArray())
    {
        for (const JsonValue& propertyValue : value["properties"].GetArray())
        {
            if (!propertyValue.IsObject())
                continue;

            ObjectKeyValue property;
            property.key = scene_json::stringOr(propertyValue, "key", property.key);
            const std::string type = scene_json::stringOr(propertyValue, "type", "String");
            if (type == "Int")
            {
                property.type = "Int";
                if (propertyValue.HasMember("value") && propertyValue["value"].IsNumber())
                    property.intValue = propertyValue["value"].GetInt();
            }
            else if (type == "Float")
            {
                property.type = "Float";
                if (propertyValue.HasMember("value") && propertyValue["value"].IsNumber())
                    property.floatValue = propertyValue["value"].GetFloat();
            }
            else
            {
                property.type = "String";
                property.stringValue = scene_json::stringOr(propertyValue, "value", property.stringValue);
            }
            shape.properties.push_back(std::move(property));
        }
    }
    return shape;
}

// Preserve non-finite edits for undo. The strict file parser rejects these tokens before publication.
void writeShapeFloat(scene_json::JsonWriter& writer, float value)
{
    if (std::isfinite(value))
        writer.Double(value);
    else if (std::isnan(value))
        writer.RawValue("NaN", 3, rapidjson::kNumberType);
    else if (value < 0)
        writer.RawValue("-Infinity", 9, rapidjson::kNumberType);
    else
        writer.RawValue("Infinity", 8, rapidjson::kNumberType);
}

void writeShapeVec2Value(scene_json::JsonWriter& writer, const SceneVec2& value)
{
    writer.StartObject();
    writer.Key("x");
    writeShapeFloat(writer, value.x);
    writer.Key("y");
    writeShapeFloat(writer, value.y);
    writer.EndObject();
}

void writeShapeVec2(scene_json::JsonWriter& writer, const char* key, const SceneVec2& value)
{
    writer.Key(key);
    writeShapeVec2Value(writer, value);
}

void writeShapeSize(scene_json::JsonWriter& writer, const char* key, const SceneSize& value)
{
    writer.Key(key);
    writer.StartObject();
    writer.Key("width");
    writeShapeFloat(writer, value.width);
    writer.Key("height");
    writeShapeFloat(writer, value.height);
    writer.EndObject();
}

void writeShapeColor(scene_json::JsonWriter& writer, const char* key, const SceneColor& value)
{
    writer.Key(key);
    writer.StartObject();
    writer.Key("r");
    writeShapeFloat(writer, value.r);
    writer.Key("g");
    writeShapeFloat(writer, value.g);
    writer.Key("b");
    writeShapeFloat(writer, value.b);
    writer.Key("a");
    writeShapeFloat(writer, value.a);
    writer.EndObject();
}

void writeShape(rapidjson::PrettyWriter<rapidjson::StringBuffer>& writer, const LayerShape& shape)
{
    writer.StartObject();
    writer.Key("id");
    writer.String(shape.id.c_str());
    writer.Key("type");
    writer.String(shape.type.c_str());
    writer.Key("name");
    writer.String(shape.name.c_str());
    writer.Key("visible");
    writer.Bool(shape.visible);
    writer.Key("locked");
    writer.Bool(shape.locked);
    writeShapeVec2(writer, "position", shape.position);
    writer.Key("rotation");
    writeShapeFloat(writer, shape.rotation);
    writeShapeColor(writer, "color", shape.color);
    writeShapeColor(writer, "strokeColor", shape.strokeColor);
    writer.Key("opacity");
    writer.Int(std::clamp(shape.opacity, 0, 255));
    writeShapeSize(writer, "size", shape.size);
    writer.Key("radius");
    writeShapeFloat(writer, shape.radius);
    writer.Key("segments");
    writer.Int(std::clamp(shape.segments, 3, 256));
    writer.Key("points");
    writer.StartArray();
    for (const SceneVec2& point : shape.points)
        writeShapeVec2Value(writer, point);
    writer.EndArray();
    writer.Key("properties");
    writer.StartArray();
    for (const ObjectKeyValue& property : shape.properties)
    {
        writer.StartObject();
        writer.Key("key");
        writer.String(property.key.c_str());
        writer.Key("type");
        writer.String(property.type.c_str());
        writer.Key("value");
        if (property.type == "Int")
            writer.Int(property.intValue);
        else if (property.type == "Float")
            writeShapeFloat(writer, property.floatValue);
        else
            writer.String(property.stringValue.c_str());
        writer.EndObject();
    }
    writer.EndArray();
    writer.EndObject();
}

bool startsWithShapePrefix(const std::string& id)
{
    constexpr const char* kPrefix = "shape_";
    return id.rfind(kPrefix, 0) == 0;
}

int suffixedNameNumber(const std::string& name, const std::string& baseName)
{
    const std::string prefix = baseName + "_";
    if (name.rfind(prefix, 0) != 0)
        return 0;

    const std::string suffix = name.substr(prefix.size());
    if (suffix.empty() ||
        !std::all_of(suffix.begin(), suffix.end(), [](unsigned char value) { return std::isdigit(value); }))
    {
        return 0;
    }
    return std::stoi(suffix);
}

std::string shapePluginToJson(const std::string& selectedShapeId,
                              int nextShapeSerial,
                              const std::vector<LayerShape>& shapes)
{
    rapidjson::StringBuffer buffer;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
    writer.StartObject();
    writer.Key("selectedShapeId");
    writer.String(selectedShapeId.c_str());
    writer.Key("nextShapeSerial");
    writer.Int(nextShapeSerial);
    writer.Key("shapes");
    writer.StartArray();
    for (const LayerShape& shape : shapes)
        writeShape(writer, shape);
    writer.EndArray();
    writer.EndObject();
    return std::string(buffer.GetString(), buffer.GetSize());
}
}  // namespace

bool LayerDocument::open(const std::filesystem::path& path)
{
    m_lastError.clear();
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        m_lastError = "Failed to open layer file: " + pathText(path);
        return false;
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    if (!loadFromJson(buffer.str()))
        return false;

    m_path = path.lexically_normal();
    setSceneDirty(false);
    resetSceneUndoHistory();
    ++m_loadRevision;
    return true;
}

bool LayerDocument::save()
{
    if (!requireWritable(m_path, m_lastError))
        return false;
    m_lastError.clear();
    if (m_path.empty())
    {
        m_lastError = "Layer document path is empty.";
        return false;
    }

    const std::string json = toJson();
    LayerDocument validation;
    if (!validation.loadFromJson(json))
    {
        m_lastError = validation.lastError();
        return false;
    }
    if (!publishFile(m_path, json, PublishMode::Replace, m_lastError))
        return false;

    markSceneSaved();
    return true;
}

bool LayerDocument::isDirty() const
{
    return isSceneDirty();
}

std::string LayerDocument::getDisplayName() const
{
    return m_path.empty() ? "Untitled.layer" : pathText(m_path.filename());
}

const std::filesystem::path& LayerDocument::path() const
{
    return m_path;
}

std::string LayerDocument::lastError() const
{
    return m_lastError;
}

bool LayerDocument::createDefaultFile(const std::filesystem::path& path, std::string& message)
{
    if (!requireWritable(path, message))
        return false;
    message.clear();
    LayerDocument document;
    document.resetToDefault();
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error)
    {
        message = "Failed to create directory: " + pathText(path.parent_path());
        return false;
    }

    const std::string json = document.toJson();
    if (!document.loadFromJson(json))
    {
        message = document.lastError();
        return false;
    }
    return publishFile(path, json, PublishMode::CreateNew, message);
}

bool LayerDocument::hasShapeSelection() const
{
    return !m_selectedShapeId.empty() && selectedShape();
}

const std::string& LayerDocument::selectedShapeId() const
{
    return m_selectedShapeId;
}

bool LayerDocument::selectShape(const std::string& id)
{
    const auto it = std::find_if(m_shapes.begin(), m_shapes.end(), [&](const LayerShape& shape) {
        return shape.id == id;
    });
    if (it == m_shapes.end())
        return false;
    m_selectedShapeId = id;
    clearNodeSelection();
    return true;
}

void LayerDocument::clearShapeSelection()
{
    m_selectedShapeId.clear();
    if (selectedNodeId().empty())
        selectNode("root");
}

LayerShape* LayerDocument::selectedShape()
{
    auto it = std::find_if(m_shapes.begin(), m_shapes.end(), [&](const LayerShape& shape) {
        return shape.id == m_selectedShapeId;
    });
    return it == m_shapes.end() ? nullptr : &*it;
}

const LayerShape* LayerDocument::selectedShape() const
{
    auto it = std::find_if(m_shapes.begin(), m_shapes.end(), [&](const LayerShape& shape) {
        return shape.id == m_selectedShapeId;
    });
    return it == m_shapes.end() ? nullptr : &*it;
}

std::vector<LayerShape>& LayerDocument::shapes()
{
    return m_shapes;
}

const std::vector<LayerShape>& LayerDocument::shapes() const
{
    return m_shapes;
}

LayerShape* LayerDocument::addShape(const std::string& type)
{
    if (isReadOnly())
        return nullptr;
    beginUndoTransaction();
    LayerShape shape = defaultShape(type);
    const EditorPreferencesService preferences;
    shape.color = preferences.shapeFillColor();
    shape.strokeColor = preferences.shapeStrokeColor();
    shape.id = nextShapeId();
    shape.name = nextUniqueShapeName(shape.type);
    m_shapes.push_back(std::move(shape));
    LayerShape* added = &m_shapes.back();
    m_selectedShapeId = added->id;
    clearNodeSelection();
    markDirty();
    commitUndoTransaction();
    return added;
}

bool LayerDocument::canDeleteShape(const std::string& id) const
{
    if (isReadOnly())
        return false;
    return std::any_of(m_shapes.begin(), m_shapes.end(), [&](const LayerShape& shape) {
        return shape.id == id;
    });
}

bool LayerDocument::deleteShape(const std::string& id)
{
    if (isReadOnly())
        return false;
    auto it = std::find_if(m_shapes.begin(), m_shapes.end(), [&](const LayerShape& shape) {
        return shape.id == id;
    });
    if (it == m_shapes.end())
        return false;

    beginUndoTransaction();
    m_shapes.erase(it);
    if (m_selectedShapeId == id)
    {
        m_selectedShapeId.clear();
        selectNode("root");
    }
    markDirty();
    commitUndoTransaction();
    return true;
}

const DocumentGenMeta& LayerDocument::genMeta() const
{
    return m_genMeta;
}

std::uint64_t LayerDocument::loadRevision() const
{
    return m_loadRevision;
}

bool LayerDocument::loadFromJson(const std::string& json)
{
    rapidjson::Document document;
    document.Parse<kDocumentJsonParseFlags>(json.c_str());
    if (document.HasParseError())
    {
        m_lastError = "Invalid layer JSON: ";
        m_lastError += rapidjson::GetParseError_En(document.GetParseError());
        m_lastError += " at offset " + std::to_string(document.GetErrorOffset()) + ".";
        return false;
    }

    if (!document.IsObject())
    {
        m_lastError = "Invalid layer JSON: root must be an object.";
        return false;
    }

    const std::string type = scene_json::stringOr(document, "type", "layer");
    if (type != "layer")
    {
        m_lastError = "Invalid layer JSON: type must be \"layer\".";
        return false;
    }

    m_version = static_cast<int>(scene_json::numberOr(document, "version", static_cast<float>(kCurrentVersion)));
    if (document.HasMember("root"))
        loadSceneRootFromJson(document["root"]);
    else
        resetSceneToDefault();

    m_selectedShapeId.clear();
    m_shapes.clear();
    m_nextShapeSerial = 1;

    if (document.HasMember("plugins") && document["plugins"].IsObject())
    {
        const JsonValue& plugins = document["plugins"];
        if (plugins.HasMember("shape") && plugins["shape"].IsObject())
        {
            const JsonValue& shapePlugin = plugins["shape"];
            m_selectedShapeId = scene_json::stringOr(shapePlugin, "selectedShapeId", "");
            m_nextShapeSerial = std::max(1, scene_json::intOr(shapePlugin, "nextShapeSerial", 1));
            if (shapePlugin.HasMember("shapes") && shapePlugin["shapes"].IsArray())
            {
                for (const JsonValue& shapeValue : shapePlugin["shapes"].GetArray())
                    m_shapes.push_back(parseShape(shapeValue));
            }
        }
    }
    scanShapeIds();
    if (!m_selectedShapeId.empty() && !selectedShape())
        m_selectedShapeId.clear();
    if (!m_selectedShapeId.empty())
        clearNodeSelection();
    m_genMeta.readFrom(document);
    return true;
}

std::string LayerDocument::toJson() const
{
    rapidjson::StringBuffer buffer;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
    writer.StartObject();
    writer.Key("type");
    writer.String("layer");
    writer.Key("version");
    writer.Int(kCurrentVersion);
    writer.Key("root");
    writeSceneRootJson(writer);
    writer.Key("plugins");
    writer.StartObject();
    writer.Key("shape");
    writer.StartObject();
    writer.Key("selectedShapeId");
    writer.String(m_selectedShapeId.c_str());
    writer.Key("nextShapeSerial");
    writer.Int(m_nextShapeSerial);
    writer.Key("shapes");
    writer.StartArray();
    for (const LayerShape& shape : m_shapes)
        writeShape(writer, shape);
    writer.EndArray();
    writer.EndObject();
    writer.EndObject();
    m_genMeta.writeTo(writer);
    writer.EndObject();
    return std::string(buffer.GetString(), buffer.GetSize());
}

void LayerDocument::resetToDefault()
{
    resetSceneToDefault();
    m_selectedShapeId.clear();
    m_shapes.clear();
    m_version = kCurrentVersion;
    m_nextShapeSerial = 1;
    m_lastError.clear();
    m_genMeta.clear();
    resetSceneUndoHistory();
}

std::string LayerDocument::nextShapeId()
{
    std::string id;
    do
    {
        id = "shape_" + std::to_string(m_nextShapeSerial++);
    } while (std::any_of(m_shapes.begin(), m_shapes.end(), [&](const LayerShape& shape) { return shape.id == id; }));
    return id;
}

void LayerDocument::scanShapeIds()
{
    for (const LayerShape& shape : m_shapes)
    {
        if (startsWithShapePrefix(shape.id))
        {
            const std::string suffix = shape.id.substr(6);
            if (!suffix.empty() &&
                std::all_of(suffix.begin(), suffix.end(), [](unsigned char value) { return std::isdigit(value); }))
            {
                m_nextShapeSerial = std::max(m_nextShapeSerial, std::stoi(suffix) + 1);
            }
        }
    }
}

std::string LayerDocument::nextUniqueShapeName(const std::string& baseName) const
{
    int maxNumber = 0;
    for (const LayerShape& shape : m_shapes)
        maxNumber = std::max(maxNumber, suffixedNameNumber(shape.name, baseName));
    return baseName + "_" + std::to_string(maxNumber + 1);
}

void LayerDocument::onSceneNodeSelected()
{
    m_selectedShapeId.clear();
}

void LayerDocument::onSceneNodeSelectionCleared() {}

std::string LayerDocument::captureSceneExtensionJson() const
{
    return shapePluginToJson(m_selectedShapeId, m_nextShapeSerial, m_shapes);
}

void LayerDocument::restoreSceneExtensionJson(const std::string& json)
{
    rapidjson::Document document;
    document.Parse<kSnapshotParseFlags>(json.c_str());
    if (document.HasParseError() || !document.IsObject())
        return;

    m_selectedShapeId.clear();
    m_shapes.clear();
    m_nextShapeSerial = 1;

    m_selectedShapeId = scene_json::stringOr(document, "selectedShapeId", "");
    m_nextShapeSerial = std::max(1, scene_json::intOr(document, "nextShapeSerial", 1));
    if (document.HasMember("shapes") && document["shapes"].IsArray())
    {
        for (const JsonValue& shapeValue : document["shapes"].GetArray())
            m_shapes.push_back(parseShape(shapeValue));
    }
    scanShapeIds();
    if (!m_selectedShapeId.empty() && !selectedShape())
        m_selectedShapeId.clear();
    if (!m_selectedShapeId.empty())
        clearNodeSelection();
}

void LayerDocument::writeSceneExtensionSnapshot(rapidjson::PrettyWriter<rapidjson::StringBuffer>& writer,
                                                const std::string& extensionJson) const
{
    writer.Key("shape");
    writer.String(extensionJson.c_str());
}

std::string LayerDocument::sceneDirtyExtensionJson(const std::string& extensionJson) const
{
    rapidjson::Document document;
    document.Parse<kSnapshotParseFlags>(extensionJson.c_str());
    if (document.HasParseError() || !document.IsObject())
        return extensionJson;

    rapidjson::StringBuffer buffer;
    rapidjson::PrettyWriter<rapidjson::StringBuffer, rapidjson::UTF8<>, rapidjson::UTF8<>, rapidjson::CrtAllocator,
                            rapidjson::kWriteNanAndInfFlag> writer(buffer);
    writer.StartObject();
    writer.Key("nextShapeSerial");
    writer.Int(scene_json::intOr(document, "nextShapeSerial", 1));
    writer.Key("shapes");
    if (document.HasMember("shapes") && document["shapes"].IsArray())
        document["shapes"].Accept(writer);
    else
    {
        writer.StartArray();
        writer.EndArray();
    }
    writer.EndObject();
    return std::string(buffer.GetString(), buffer.GetSize());
}
}  // namespace editor
