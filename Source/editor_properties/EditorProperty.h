#pragma once

#include "scene/SceneDocument.h"
#include "scene/inspector/SceneNodeInspectorState.h"
#include "ui/widgets/PropertyEdit.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace editor
{
class EditorContext;

struct EditorPropertyContext
{
    EditorContext* editorContext = nullptr;
    SceneDocument& document;
    SceneNode& node;
    SceneNodeInspectorState& inspector;
};

class InspectorPropertyEdit final
{
public:
    InspectorPropertyEdit(SceneDocument& document, SceneNodeInspectorState& inspector, const std::string& key);
    bool canWrite() const;
    PropertyEditPhase finish(bool changed) const;

private:
    SceneDocument& m_document;
    SceneNodeInspectorState& m_inspector;
    std::string m_key;
    std::uint64_t m_generation = 0;
    bool m_prepared = false;
};

class EditorProperty
{
public:
    EditorProperty(std::string id, std::string label, bool disableWhenNodeLocked = true);
    virtual ~EditorProperty() = default;

    const std::string& id() const;
    const std::string& label() const;
    void drawWithState(EditorPropertyContext& context);
    virtual void draw(EditorPropertyContext& context) = 0;

private:
    std::string m_id;
    std::string m_label;
    bool m_disableWhenNodeLocked = true;
};

struct EditorPropertyGroup
{
    std::string label;
    std::vector<std::unique_ptr<EditorProperty>> properties;
};

void drawEditorPropertyGroups(EditorPropertyContext& context, const std::vector<EditorPropertyGroup>& groups);
}  // namespace editor
