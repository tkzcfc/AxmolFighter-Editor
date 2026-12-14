#include "editor_properties/FloatEditorProperty.h"

#include "imgui.h"

namespace editor
{
FloatEditorProperty::FloatEditorProperty(std::string id, std::string label, float& value, Callback afterEdit)
    : EditorProperty(std::move(id), std::move(label)), m_value(value), m_afterEdit(std::move(afterEdit))
{}

void FloatEditorProperty::draw(EditorPropertyContext& context)
{
    InspectorPropertyEdit edit(context.document, context.inspector, id());
    float value = m_value;
    const bool changed = ImGui::DragFloat(label().c_str(), &value);
    if (changed && edit.canWrite())
        m_value = value;
    const auto phase = edit.finish(changed);
    if (phase.deactivatedAfterEdit && m_afterEdit)
        m_afterEdit(context);
}
}  // namespace editor
