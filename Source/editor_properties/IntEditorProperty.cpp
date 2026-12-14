#include "editor_properties/IntEditorProperty.h"

#include "imgui.h"

#include <algorithm>

namespace editor
{
IntEditorProperty::IntEditorProperty(std::string id, std::string label, int& value, int minValue, int maxValue)
    : EditorProperty(std::move(id), std::move(label)), m_value(value), m_minValue(minValue), m_maxValue(maxValue)
{}

void IntEditorProperty::draw(EditorPropertyContext& context)
{
    InspectorPropertyEdit edit(context.document, context.inspector, id());
    int value = m_value;
    const bool changed = ImGui::DragInt(label().c_str(), &value, 1.0f, m_minValue, m_maxValue);
    if (changed && edit.canWrite())
        m_value = std::clamp(value, m_minValue, m_maxValue);
    edit.finish(changed);
}
}  // namespace editor
