#pragma once

#include "scene/SceneTypes.h"

#include "rapidjson/document.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"

#include <string>

namespace editor::scene_json
{
using JsonValue = rapidjson::Value;
using JsonWriter = rapidjson::PrettyWriter<rapidjson::StringBuffer>;

inline float numberOr(const JsonValue& object, const char* key, float fallback)
{
    if (!object.IsObject() || !object.HasMember(key) || !object[key].IsNumber())
        return fallback;
    return object[key].GetFloat();
}

inline bool boolOr(const JsonValue& object, const char* key, bool fallback)
{
    if (!object.IsObject() || !object.HasMember(key) || !object[key].IsBool())
        return fallback;
    return object[key].GetBool();
}

inline int intOr(const JsonValue& object, const char* key, int fallback)
{
    if (!object.IsObject() || !object.HasMember(key) || !object[key].IsInt())
        return fallback;
    return object[key].GetInt();
}

inline std::string stringOr(const JsonValue& object, const char* key, const std::string& fallback)
{
    if (!object.IsObject() || !object.HasMember(key) || !object[key].IsString())
        return fallback;
    return object[key].GetString();
}

inline SceneVec2 vec2ValueOr(const JsonValue& value, SceneVec2 fallback)
{
    if (!value.IsObject())
        return fallback;
    fallback.x = numberOr(value, "x", fallback.x);
    fallback.y = numberOr(value, "y", fallback.y);
    return fallback;
}

inline SceneVec2 vec2Or(const JsonValue& object, const char* key, SceneVec2 fallback)
{
    if (!object.IsObject() || !object.HasMember(key))
        return fallback;
    return vec2ValueOr(object[key], fallback);
}

inline SceneSize sizeOr(const JsonValue& object, const char* key, SceneSize fallback)
{
    if (!object.IsObject() || !object.HasMember(key) || !object[key].IsObject())
        return fallback;

    const JsonValue& value = object[key];
    fallback.width = numberOr(value, "width", fallback.width);
    fallback.height = numberOr(value, "height", fallback.height);
    return fallback;
}

inline SceneColor colorOr(const JsonValue& object, const char* key, SceneColor fallback)
{
    if (!object.IsObject() || !object.HasMember(key) || !object[key].IsObject())
        return fallback;

    const JsonValue& value = object[key];
    fallback.r = numberOr(value, "r", fallback.r);
    fallback.g = numberOr(value, "g", fallback.g);
    fallback.b = numberOr(value, "b", fallback.b);
    fallback.a = numberOr(value, "a", fallback.a);
    return fallback;
}

inline void writeVec2Value(JsonWriter& writer, const SceneVec2& value)
{
    writer.StartObject();
    writer.Key("x");
    writer.Double(value.x);
    writer.Key("y");
    writer.Double(value.y);
    writer.EndObject();
}

inline void writeVec2(JsonWriter& writer, const char* key, const SceneVec2& value)
{
    writer.Key(key);
    writeVec2Value(writer, value);
}

inline void writeSize(JsonWriter& writer, const char* key, const SceneSize& value)
{
    writer.Key(key);
    writer.StartObject();
    writer.Key("width");
    writer.Double(value.width);
    writer.Key("height");
    writer.Double(value.height);
    writer.EndObject();
}

inline void writeColor(JsonWriter& writer, const char* key, const SceneColor& value)
{
    writer.Key(key);
    writer.StartObject();
    writer.Key("r");
    writer.Double(value.r);
    writer.Key("g");
    writer.Double(value.g);
    writer.Key("b");
    writer.Double(value.b);
    writer.Key("a");
    writer.Double(value.a);
    writer.EndObject();
}
}  // namespace editor::scene_json
