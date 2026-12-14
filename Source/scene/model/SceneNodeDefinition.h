#pragma once

#include "scene/SceneTypes.h"

#include <array>
#include <string_view>

namespace editor
{
enum class SceneNodeKind
{
    Node,
    Object,
    Sprite,
    Label,
    Spine,
    FrameAnimation
};

struct SceneNodeDefinition
{
    SceneNodeKind kind;
    std::string_view typeId;
    std::string_view displayName;
    std::string_view defaultName;
    bool canHaveChildren;
};

const std::array<SceneNodeDefinition, 6>& sceneNodeDefinitions();
const SceneNodeDefinition* findSceneNodeDefinition(std::string_view typeId);
const SceneNodeDefinition& sceneNodeDefinition(SceneNodeKind kind);
void initializeSceneNode(SceneNode& node, const SceneNodeDefinition& definition);
}  // namespace editor
