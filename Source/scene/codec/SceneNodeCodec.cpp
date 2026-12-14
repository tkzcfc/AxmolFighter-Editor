#include "scene/codec/SceneNodeCodec.h"

#include "scene/model/SceneNodeDefinition.h"
#include "scene/model/SceneNodeRules.h"

#include <algorithm>
#include <map>
#include <string>
#include <utility>

namespace editor::scene_codec
{
using scene_json::JsonValue;
using scene_json::JsonWriter;

namespace
{
void readNodeData(SceneNode& node, const JsonValue& value)
{
    node.node.drawFill = scene_json::boolOr(value, "drawFill", node.node.drawFill);
}

void writeNodeData(JsonWriter& writer, const SceneNode& node)
{
    writer.Key("drawFill");
    writer.Bool(node.node.drawFill);
}

void readObjectData(SceneNode& node, const JsonValue& value)
{
    if (!value.HasMember("object") || !value["object"].IsObject())
        return;

    const JsonValue& object = value["object"];
    node.object.previewSourceType =
        normalizePreviewSourceType(scene_json::stringOr(object, "previewSourceType", node.object.previewSourceType));
    node.object.previewImagePath = scene_json::stringOr(object, "previewImagePath", node.object.previewImagePath);
    node.object.previewAtlasPath = scene_json::stringOr(object, "previewAtlasPath", node.object.previewAtlasPath);
    node.object.previewFrameName = scene_json::stringOr(object, "previewFrameName", node.object.previewFrameName);
    node.object.note = scene_json::stringOr(object, "note", node.object.note);
    node.object.noteColor = scene_json::colorOr(object, "noteColor", node.object.noteColor);
    node.object.noteFontSize = scene_json::numberOr(object, "noteFontSize", node.object.noteFontSize);
    node.object.noteOutlineEnabled = scene_json::boolOr(object, "noteOutlineEnabled", node.object.noteOutlineEnabled);
    node.object.noteOutlineColor = scene_json::colorOr(object, "noteOutlineColor", node.object.noteOutlineColor);
    node.object.noteOutlineSize = scene_json::numberOr(object, "noteOutlineSize", node.object.noteOutlineSize);
    node.object.properties.clear();

    if (!object.HasMember("properties") || !object["properties"].IsArray())
        return;

    for (const JsonValue& propertyValue : object["properties"].GetArray())
    {
        if (!propertyValue.IsObject())
            continue;

        ObjectKeyValue property;
        property.key = scene_json::stringOr(propertyValue, "key", property.key);
        property.type = normalizeObjectValueType(scene_json::stringOr(propertyValue, "type", property.type));
        if (property.type == kObjectValueInt)
            property.intValue = scene_json::intOr(propertyValue, "value", property.intValue);
        else if (property.type == kObjectValueFloat)
            property.floatValue = scene_json::numberOr(propertyValue, "value", property.floatValue);
        else
            property.stringValue = scene_json::stringOr(propertyValue, "value", property.stringValue);
        node.object.properties.push_back(std::move(property));
    }
}

void writeObjectData(JsonWriter& writer, const SceneNode& node)
{
    writer.Key("object");
    writer.StartObject();
    writer.Key("previewSourceType");
    writer.String(normalizePreviewSourceType(node.object.previewSourceType).c_str());
    writer.Key("previewImagePath");
    writer.String(node.object.previewImagePath.c_str());
    writer.Key("previewAtlasPath");
    writer.String(node.object.previewAtlasPath.c_str());
    writer.Key("previewFrameName");
    writer.String(node.object.previewFrameName.c_str());
    writer.Key("note");
    writer.String(node.object.note.c_str());
    scene_json::writeColor(writer, "noteColor", node.object.noteColor);
    writer.Key("noteFontSize");
    writer.Double(node.object.noteFontSize);
    writer.Key("noteOutlineEnabled");
    writer.Bool(node.object.noteOutlineEnabled);
    scene_json::writeColor(writer, "noteOutlineColor", node.object.noteOutlineColor);
    writer.Key("noteOutlineSize");
    writer.Double(node.object.noteOutlineSize);
    writer.Key("properties");
    writer.StartArray();
    for (const ObjectKeyValue& property : node.object.properties)
    {
        const std::string type = normalizeObjectValueType(property.type);
        writer.StartObject();
        writer.Key("key");
        writer.String(property.key.c_str());
        writer.Key("type");
        writer.String(type.c_str());
        writer.Key("value");
        if (type == kObjectValueInt)
            writer.Int(property.intValue);
        else if (type == kObjectValueFloat)
            writer.Double(property.floatValue);
        else
            writer.String(property.stringValue.c_str());
        writer.EndObject();
    }
    writer.EndArray();
    writer.EndObject();
}

void readSpriteData(SceneNode& node, const JsonValue& value)
{
    if (value.HasMember("sprite") && value["sprite"].IsObject())
    {
        const JsonValue& sprite = value["sprite"];
        node.sprite.sourceType = scene_json::stringOr(sprite, "sourceType", node.sprite.sourceType);
        node.sprite.imagePath = scene_json::stringOr(sprite, "imagePath", node.sprite.imagePath);
        node.sprite.atlasPath = scene_json::stringOr(sprite, "atlasPath", node.sprite.atlasPath);
        node.sprite.frameName = scene_json::stringOr(sprite, "frameName", node.sprite.frameName);
        node.sprite.renderType = normalizeSpriteRenderType(scene_json::stringOr(sprite, "renderType", node.sprite.renderType));
        node.sprite.blendSrc = normalizeSpriteBlendFactor(scene_json::stringOr(sprite, "blendSrc", node.sprite.blendSrc), "");
        node.sprite.blendDst =
            normalizeSpriteBlendFactor(scene_json::stringOr(sprite, "blendDst", node.sprite.blendDst), "");
        node.sprite.sliceCenterOrigin = scene_json::vec2Or(sprite, "sliceCenterOrigin", node.sprite.sliceCenterOrigin);
        node.sprite.sliceCenterSize = scene_json::vec2Or(sprite, "sliceCenterSize", node.sprite.sliceCenterSize);
    }
}

void writeSpriteData(JsonWriter& writer, const SceneNode& node)
{
    writer.Key("sprite");
    writer.StartObject();
    writer.Key("sourceType");
    writer.String(node.sprite.sourceType.c_str());
    writer.Key("imagePath");
    writer.String(node.sprite.imagePath.c_str());
    writer.Key("atlasPath");
    writer.String(node.sprite.atlasPath.c_str());
    writer.Key("frameName");
    writer.String(node.sprite.frameName.c_str());
    writer.Key("renderType");
    writer.String(normalizeSpriteRenderType(node.sprite.renderType).c_str());
    writer.Key("blendSrc");
    writer.String(normalizeSpriteBlendFactor(node.sprite.blendSrc, "").c_str());
    writer.Key("blendDst");
    writer.String(normalizeSpriteBlendFactor(node.sprite.blendDst, "").c_str());
    scene_json::writeVec2(writer, "sliceCenterOrigin", node.sprite.sliceCenterOrigin);
    scene_json::writeVec2(writer, "sliceCenterSize", node.sprite.sliceCenterSize);
    writer.EndObject();
}

void readLabelData(SceneNode& node, const JsonValue& value)
{
    if (!value.HasMember("label") || !value["label"].IsObject())
        return;

    const JsonValue& label = value["label"];
    node.label.text = scene_json::stringOr(label, "text", node.label.text);
    node.label.fontType = scene_json::stringOr(label, "fontType", node.label.fontType);
    node.label.fontName = scene_json::stringOr(label, "fontName", node.label.fontName);
    node.label.fontPath = scene_json::stringOr(label, "fontPath", node.label.fontPath);
    node.label.fontSize = scene_json::numberOr(label, "fontSize", node.label.fontSize);
    node.label.autoSizeMode = scene_json::stringOr(label, "autoSizeMode", node.label.autoSizeMode);
    node.label.horizontalAlignment = scene_json::stringOr(label, "horizontalAlignment", node.label.horizontalAlignment);
    node.label.verticalAlignment = scene_json::stringOr(label, "verticalAlignment", node.label.verticalAlignment);
    node.label.color = scene_json::colorOr(label, "color", node.label.color);
    node.label.outlineEnabled = scene_json::boolOr(label, "outlineEnabled", node.label.outlineEnabled);
    node.label.outlineSize = scene_json::numberOr(label, "outlineSize", node.label.outlineSize);
    node.label.outlineColor = scene_json::colorOr(label, "outlineColor", node.label.outlineColor);
    node.label.shadowEnabled = scene_json::boolOr(label, "shadowEnabled", node.label.shadowEnabled);
    node.label.shadowOffset = {scene_json::numberOr(label, "shadowOffsetX", node.label.shadowOffset.x),
                               scene_json::numberOr(label, "shadowOffsetY", node.label.shadowOffset.y)};
    node.label.shadowColor = scene_json::colorOr(label, "shadowColor", node.label.shadowColor);
    if (node.label.fontType == "BMFont")
        node.label.outlineEnabled = false;
}

void writeLabelData(JsonWriter& writer, const SceneNode& node)
{
    writer.Key("label");
    writer.StartObject();
    writer.Key("text");
    writer.String(node.label.text.c_str());
    writer.Key("fontType");
    writer.String(node.label.fontType.c_str());
    writer.Key("fontName");
    writer.String(node.label.fontName.c_str());
    writer.Key("fontPath");
    writer.String(node.label.fontPath.c_str());
    writer.Key("fontSize");
    writer.Double(node.label.fontSize);
    writer.Key("autoSizeMode");
    writer.String(node.label.autoSizeMode.c_str());
    writer.Key("horizontalAlignment");
    writer.String(node.label.horizontalAlignment.c_str());
    writer.Key("verticalAlignment");
    writer.String(node.label.verticalAlignment.c_str());
    scene_json::writeColor(writer, "color", node.label.color);
    writer.Key("outlineEnabled");
    writer.Bool(node.label.outlineEnabled);
    writer.Key("outlineSize");
    writer.Double(node.label.outlineSize);
    scene_json::writeColor(writer, "outlineColor", node.label.outlineColor);
    writer.Key("shadowEnabled");
    writer.Bool(node.label.shadowEnabled);
    writer.Key("shadowOffsetX");
    writer.Double(node.label.shadowOffset.x);
    writer.Key("shadowOffsetY");
    writer.Double(node.label.shadowOffset.y);
    scene_json::writeColor(writer, "shadowColor", node.label.shadowColor);
    writer.EndObject();
}

void readSpineData(SceneNode& node, const JsonValue& value)
{
    if (!value.HasMember("spine") || !value["spine"].IsObject())
        return;

    const JsonValue& spine = value["spine"];
    node.spine.jsonPath = scene_json::stringOr(spine, "jsonPath", node.spine.jsonPath);
    node.spine.atlasPath = scene_json::stringOr(spine, "atlasPath", node.spine.atlasPath);
    node.spine.animationName = scene_json::stringOr(spine, "animationName", node.spine.animationName);
    node.spine.skinName = scene_json::stringOr(spine, "skinName", node.spine.skinName);
    node.spine.loop = scene_json::boolOr(spine, "loop", node.spine.loop);
    node.spine.timeScale = scene_json::numberOr(spine, "timeScale", node.spine.timeScale);
    node.spine.debugBones = scene_json::boolOr(spine, "debugBones", node.spine.debugBones);
    node.spine.debugSlots = scene_json::boolOr(spine, "debugSlots", node.spine.debugSlots);
    node.spine.debugMeshes = scene_json::boolOr(spine, "debugMeshes", node.spine.debugMeshes);
    node.spine.autoSize = scene_json::boolOr(spine, "autoSize", node.spine.autoSize);
}

void writeSpineData(JsonWriter& writer, const SceneNode& node)
{
    writer.Key("spine");
    writer.StartObject();
    writer.Key("jsonPath");
    writer.String(node.spine.jsonPath.c_str());
    writer.Key("atlasPath");
    writer.String(node.spine.atlasPath.c_str());
    writer.Key("animationName");
    writer.String(node.spine.animationName.c_str());
    writer.Key("skinName");
    writer.String(node.spine.skinName.c_str());
    writer.Key("loop");
    writer.Bool(node.spine.loop);
    writer.Key("timeScale");
    writer.Double(node.spine.timeScale);
    writer.Key("debugBones");
    writer.Bool(node.spine.debugBones);
    writer.Key("debugSlots");
    writer.Bool(node.spine.debugSlots);
    writer.Key("debugMeshes");
    writer.Bool(node.spine.debugMeshes);
    writer.Key("autoSize");
    writer.Bool(node.spine.autoSize);
    writer.EndObject();
}

void writePreviewVariables(JsonWriter& writer,
                           const std::map<std::string, std::string>& variables)
{
    writer.Key("previewVars");
    writer.StartObject();
    for (const auto& [key, value] : variables)
    {
        writer.Key(key.c_str());
        writer.String(value.c_str());
    }
    writer.EndObject();
}

void readFrameAnimationData(SceneNode& node, const JsonValue& value)
{
    if (!value.HasMember("frameAnimation") || !value["frameAnimation"].IsObject())
        return;

    const JsonValue& data = value["frameAnimation"];
    node.frameAnimation.aniPath  = scene_json::stringOr(data, "aniPath", node.frameAnimation.aniPath);
    node.frameAnimation.blendSrc = normalizeSpriteBlendFactor(scene_json::stringOr(data, "blendSrc", node.frameAnimation.blendSrc), "");
    node.frameAnimation.blendDst = normalizeSpriteBlendFactor(scene_json::stringOr(data, "blendDst", node.frameAnimation.blendDst), "");
    node.frameAnimation.playing  = scene_json::boolOr(data, "playing", node.frameAnimation.playing);
    node.frameAnimation.loop     = scene_json::boolOr(data, "loop", node.frameAnimation.loop);
    if (data.HasMember("previewVars") && data["previewVars"].IsObject())
    {
        node.frameAnimation.previewVars.clear();
        for (auto it = data["previewVars"].MemberBegin(); it != data["previewVars"].MemberEnd(); ++it)
        {
            if (it->name.IsString() && it->value.IsString() && validPreviewVariableName(it->name.GetString()))
                node.frameAnimation.previewVars[it->name.GetString()] = it->value.GetString();
        }
    }
}

void writeFrameAnimationData(JsonWriter& writer, const SceneNode& node)
{
    writer.Key("frameAnimation");
    writer.StartObject();
    writer.Key("aniPath");
    writer.String(node.frameAnimation.aniPath.c_str());
    writer.Key("blendSrc");
    writer.String(normalizeSpriteBlendFactor(node.frameAnimation.blendSrc, "").c_str());
    writer.Key("blendDst");
    writer.String(normalizeSpriteBlendFactor(node.frameAnimation.blendDst, "").c_str());
    writer.Key("playing");
    writer.Bool(node.frameAnimation.playing);
    writer.Key("loop");
    writer.Bool(node.frameAnimation.loop);
    writePreviewVariables(writer, node.frameAnimation.previewVars);
    writer.EndObject();
}

void readCustomData(SceneNodeKind kind, SceneNode& node, const JsonValue& value)
{
    switch (kind)
    {
    case SceneNodeKind::Node:
        return readNodeData(node, value);
    case SceneNodeKind::Object:
        return readObjectData(node, value);
    case SceneNodeKind::Sprite:
        return readSpriteData(node, value);
    case SceneNodeKind::Label:
        return readLabelData(node, value);
    case SceneNodeKind::Spine:
        return readSpineData(node, value);
    case SceneNodeKind::FrameAnimation:
        return readFrameAnimationData(node, value);
    }
}

void writeCustomData(SceneNodeKind kind, JsonWriter& writer, const SceneNode& node)
{
    switch (kind)
    {
    case SceneNodeKind::Node:
        return writeNodeData(writer, node);
    case SceneNodeKind::Object:
        return writeObjectData(writer, node);
    case SceneNodeKind::Sprite:
        return writeSpriteData(writer, node);
    case SceneNodeKind::Label:
        return writeLabelData(writer, node);
    case SceneNodeKind::Spine:
        return writeSpineData(writer, node);
    case SceneNodeKind::FrameAnimation:
        return writeFrameAnimationData(writer, node);
    }
}
}  // namespace

SceneNode parseNode(const JsonValue& value, const SceneNode& fallback)
{
    SceneNode node = fallback;
    if (!value.IsObject())
        return node;

    node.id = scene_json::stringOr(value, "id", node.id);
    node.type = scene_json::stringOr(value, "type", node.type);
    node.name = scene_json::stringOr(value, "name", node.name);
    node.note = scene_json::stringOr(value, "note", node.note);
    node.visible = scene_json::boolOr(value, "visible", node.visible);
    node.locked = scene_json::boolOr(value, "locked", node.locked);
    node.position = scene_json::vec2Or(value, "position", node.position);
    node.positionZ = scene_json::numberOr(value, "positionZ", node.positionZ);
    node.size = scene_json::sizeOr(value, "size", node.size);
    node.anchor = scene_json::vec2Or(value, "anchor", node.anchor);
    node.scale = scene_json::vec2Or(value, "scale", node.scale);
    node.rotation = scene_json::numberOr(value, "rotation", node.rotation);
    node.skew = scene_json::vec2Or(value, "skew", node.skew);
    node.color = scene_json::colorOr(value, "color", node.color);
    node.opacity = std::clamp(scene_json::intOr(value, "opacity", node.opacity), 0, 255);
    if (const SceneNodeDefinition* definition = findSceneNodeDefinition(node.type))
        readCustomData(definition->kind, node, value);
    node.children.clear();

    if (value.HasMember("children") && value["children"].IsArray())
    {
        int childIndex = 1;
        for (const JsonValue& childValue : value["children"].GetArray())
        {
            SceneNode child;
            child.id = "node_" + std::to_string(childIndex++);
            child.name = "Node";
            node.children.push_back(parseNode(childValue, child));
        }
    }
    return node;
}

void writeNode(JsonWriter& writer, const SceneNode& node)
{
    writer.StartObject();
    writer.Key("id");
    writer.String(node.id.c_str());
    writer.Key("type");
    writer.String(node.type.c_str());
    writer.Key("name");
    writer.String(node.name.c_str());
    writer.Key("note");
    writer.String(node.note.c_str());
    writer.Key("visible");
    writer.Bool(node.visible);
    writer.Key("locked");
    writer.Bool(node.locked);
    scene_json::writeVec2(writer, "position", node.position);
    writer.Key("positionZ");
    writer.Double(node.positionZ);
    scene_json::writeSize(writer, "size", node.size);
    scene_json::writeVec2(writer, "anchor", node.anchor);
    scene_json::writeVec2(writer, "scale", node.scale);
    writer.Key("rotation");
    writer.Double(node.rotation);
    scene_json::writeVec2(writer, "skew", node.skew);
    scene_json::writeColor(writer, "color", node.color);
    writer.Key("opacity");
    writer.Int(std::clamp(node.opacity, 0, 255));
    if (const SceneNodeDefinition* definition = findSceneNodeDefinition(node.type))
        writeCustomData(definition->kind, writer, node);
    writer.Key("children");
    writer.StartArray();
    for (const SceneNode& child : node.children)
        writeNode(writer, child);
    writer.EndArray();
    writer.EndObject();
}
}  // namespace editor::scene_codec
