#pragma once

#include "scene/node_editors/BaseNodeEditor.h"

#include <string>

namespace editor
{
class FrameAnimationNodeEditor final : public BaseNodeEditor
{
public:
    std::string_view typeId() const override;

    void appendPropertyGroups(SceneNode& node, std::vector<EditorPropertyGroup>& groups) const override;
    void drawInspector(SceneDocument& document, SceneNode& node, SceneNodeInspectorState& inspector) const override;
    std::tuple<std::string, ax::Node*> createEngineNode(const SceneNode& node,
                                                        const SceneNodeRuntimeContext& context) const override;
    std::string engineSignature(const SceneNode& node, const SceneNodeRuntimeContext& context) const override;
    bool updateEngineNode(ax::Node& runtimeNode,
                          const SceneNode& node,
                          const SceneNodeRuntimeContext& context) const override;

private:
    std::string defaultBlendSrc(const SceneNode& node) const;

    mutable std::string m_blendDefaultCacheKey;
    mutable std::string m_blendDefaultSrc = "SRC_ALPHA";
};
}  // namespace editor
