#include "scene/model/SceneNodeDefinition.h"

#include <cstdlib>

namespace editor
{
const std::array<SceneNodeDefinition, 6>& sceneNodeDefinitions()
{
    static constexpr std::array<SceneNodeDefinition, 6> definitions = {{
        {SceneNodeKind::Node, "Node", "Node", "Node", true},
        {SceneNodeKind::Object, "Object", "Object", "Object", false},
        {SceneNodeKind::Sprite, "Sprite", "Sprite", "Sprite", true},
        {SceneNodeKind::Label, "Label", "Label", "Label", true},
        {SceneNodeKind::Spine, "Spine", "Spine", "Spine", true},
        {SceneNodeKind::FrameAnimation, "FrameAnimation", "Frame Animation", "Frame Animation", true},
    }};
    return definitions;
}

const SceneNodeDefinition* findSceneNodeDefinition(std::string_view typeId)
{
    for (const auto& definition : sceneNodeDefinitions())
    {
        if (definition.typeId == typeId)
            return &definition;
    }
    return nullptr;
}

const SceneNodeDefinition& sceneNodeDefinition(SceneNodeKind kind)
{
    for (const auto& definition : sceneNodeDefinitions())
    {
        if (definition.kind == kind)
            return definition;
    }
    std::abort();
}

void initializeSceneNode(SceneNode& node, const SceneNodeDefinition& definition)
{
    node.type = definition.typeId;
    node.name = definition.defaultName;
    node.size = {100.0f, 100.0f};
    switch (definition.kind)
    {
    case SceneNodeKind::Node:
    case SceneNodeKind::Sprite:
        break;
    case SceneNodeKind::Object:
        node.anchor = {0.5f, 0.0f};
        break;
    case SceneNodeKind::Label:
        node.size = {180.0f, 48.0f};
        node.label.text = "Label";
        break;
    case SceneNodeKind::Spine:
        node.size = {160.0f, 160.0f};
        break;
    case SceneNodeKind::FrameAnimation:
        node.frameAnimation = {};
        break;
    }
}
}  // namespace editor
