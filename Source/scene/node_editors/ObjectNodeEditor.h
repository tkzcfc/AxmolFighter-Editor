#pragma once

#include "scene/node_editors/BaseNodeEditor.h"

namespace editor
{
class ObjectNodeEditor final : public BaseNodeEditor
{
public:
    std::string_view typeId() const override;

    void drawInspector(SceneDocument& document, SceneNode& node, SceneNodeInspectorState& inspector) const override;
    std::tuple<std::string, ax::Node*> createEngineNode(const SceneNode& node,
                                                        const SceneNodeRuntimeContext& context) const override;
    std::string engineSignature(const SceneNode& node, const SceneNodeRuntimeContext& context) const override;
    bool updateEngineNode(ax::Node& runtimeNode,
                          const SceneNode& node,
                          const SceneNodeRuntimeContext& context) const override;
};
}  // namespace editor
