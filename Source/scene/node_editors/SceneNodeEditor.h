#pragma once

#include "scene/SceneTypes.h"
#include "scene/inspector/SceneNodeInspectorState.h"

#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace ax
{
class Node;
}

namespace editor
{
class SceneDocument;
struct EditorPropertyGroup;

struct SceneNodeRuntimeContext
{
    int depth = 0;
};

struct SceneNodeSizeEditPolicy
{
    bool widthEditable = true;
    bool heightEditable = true;
    std::string reason;
};

class SceneNodeEditor
{
public:
    virtual ~SceneNodeEditor() = default;

    virtual std::string_view typeId() const = 0;
    virtual void appendPropertyGroups(SceneNode& node, std::vector<EditorPropertyGroup>& groups) const;
    virtual void drawInspector(SceneDocument& document, SceneNode& node, SceneNodeInspectorState& inspector) const;
    virtual SceneNodeSizeEditPolicy sizeEditPolicy(const SceneNode& node) const;
    virtual bool afterCanvasResize(SceneNode& node) const;

    std::tuple<std::string, ax::Node*> createEngineNode(const SceneNode& node) const;
    virtual std::tuple<std::string, ax::Node*> createEngineNode(const SceneNode& node,
                                                               const SceneNodeRuntimeContext& context) const = 0;
    virtual std::string engineSignature(const SceneNode& node, const SceneNodeRuntimeContext& context) const;
    virtual bool updateEngineNode(ax::Node& runtimeNode,
                                  const SceneNode& node,
                                  const SceneNodeRuntimeContext& context) const;
};

class SceneNodeEditorRegistry
{
public:
    static const SceneNodeEditorRegistry& instance();

    const SceneNodeEditor* find(std::string_view typeId) const;
    const SceneNodeEditor& fallbackEditor() const;

private:
    SceneNodeEditorRegistry();

    std::vector<std::unique_ptr<SceneNodeEditor>> m_editors;
};

}  // namespace editor
