#include "editor_properties/SizeEditorProperty.h"

#include "imgui.h"

#include <algorithm>

namespace editor
{
SizeEditorProperty::SizeEditorProperty(std::string id,
                                       std::string label,
                                       SceneSize& value,
                                       SceneNodeSizeEditPolicy policy)
    : EditorProperty(std::move(id), std::move(label)), m_value(value), m_policy(std::move(policy))
{}

void SizeEditorProperty::draw(EditorPropertyContext& context)
{
    ImGui::TextUnformatted(label().c_str());
    ImGui::PushID(id().c_str());

    auto drawAxis = [&](const char* label, float& value, bool editable) {
        float displayValue = value;
        if (!editable)
            ImGui::BeginDisabled();

        if (editable)
        {
            InspectorPropertyEdit edit(context.document, context.inspector, id());
            const bool changed = ImGui::DragFloat(label, &displayValue);
            if (changed && edit.canWrite())
                value = std::max(0.0f, displayValue);
            edit.finish(changed);
        }
        else
        {
            ImGui::InputFloat(label, &displayValue, 0.0f, 0.0f, "%.3f", ImGuiInputTextFlags_ReadOnly);
        }

        if (!editable)
        {
            ImGui::EndDisabled();
            if (!m_policy.reason.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", m_policy.reason.c_str());
        }
    };

    drawAxis("Width", m_value.width, m_policy.widthEditable);
    drawAxis("Height", m_value.height, m_policy.heightEditable);
    ImGui::PopID();
}
}  // namespace editor
