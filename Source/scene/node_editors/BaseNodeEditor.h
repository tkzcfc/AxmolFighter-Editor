#pragma once

#include "scene/node_editors/SceneNodeEditor.h"

namespace editor
{
class BaseNodeEditor : public SceneNodeEditor
{
public:
    std::string_view typeId() const override;

    void appendPropertyGroups(SceneNode& node, std::vector<EditorPropertyGroup>& groups) const override;
    std::tuple<std::string, ax::Node*> createEngineNode(const SceneNode& node,
                                                        const SceneNodeRuntimeContext& context) const override;
    std::string engineSignature(const SceneNode& node, const SceneNodeRuntimeContext& context) const override;
    bool updateEngineNode(ax::Node& runtimeNode,
                          const SceneNode& node,
                          const SceneNodeRuntimeContext& context) const override;
};
}  // namespace editor
