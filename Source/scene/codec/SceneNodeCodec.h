#pragma once

#include "infrastructure/serialization/SceneJson.h"

namespace editor::scene_codec
{
SceneNode parseNode(const scene_json::JsonValue& value, const SceneNode& fallback);
void writeNode(scene_json::JsonWriter& writer, const SceneNode& node);
}  // namespace editor::scene_codec
