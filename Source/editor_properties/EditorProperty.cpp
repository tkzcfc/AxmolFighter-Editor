#include "editor_properties/EditorProperty.h"

#include "imgui.h"

namespace editor
{
EditorProperty::EditorProperty(std::string id, std::string label, bool disableWhenNodeLocked)
    : m_id(std::move(id)), m_label(std::move(label)), m_disableWhenNodeLocked(disableWhenNodeLocked)
{}

const std::string& EditorProperty::id() const
{
    return m_id;
}

const std::string& EditorProperty::label() const
{
    return m_label;
}

void EditorProperty::drawWithState(EditorPropertyContext& context)
{
    const bool disabled = m_disableWhenNodeLocked && context.node.locked;
    if (disabled)
        ImGui::BeginDisabled();
    draw(context);
    if (disabled)
        ImGui::EndDisabled();
}

InspectorPropertyEdit::InspectorPropertyEdit(SceneDocument& document, SceneNodeInspectorState& inspector, const std::string& key)
    : m_document(document), m_inspector(inspector), m_key(key)
{
    if (!inspector.activeEditKey.empty())
    {
        inspector.invalidateLostEdit(document);
        if (inspector.activeEditKey == key)
            m_generation = inspector.transactionGeneration;
        return;
    }
    m_prepared = document.beginUndoTransaction();
    if (m_prepared)
        m_generation = document.transactionGeneration();
}

bool InspectorPropertyEdit::canWrite() const
{
    return m_generation != 0 && m_document.ownsUndoTransaction(m_generation) &&
           (m_prepared ? m_inspector.activeEditKey.empty() :
                         m_inspector.activeEditKey == m_key && m_inspector.transactionGeneration == m_generation);
}

PropertyEditPhase InspectorPropertyEdit::finish(bool changed) const
{
    if (!canWrite())
        return {};
    const PropertyEditPhase phase{changed, ImGui::IsItemActivated(), ImGui::IsItemActive(), ImGui::IsItemDeactivated(),
                                  ImGui::IsItemDeactivatedAfterEdit()};
    if (phase.changed)
        m_document.markDirty();

    const auto decision = decidePropertyEdit(m_inspector.activeEditKey, m_key, m_prepared, phase);
    if (decision.claim)
    {
        m_inspector.activeEditKey = m_key;
        m_inspector.transactionGeneration = m_generation;
    }
    if (decision.commit)
    {
        m_document.commitUndoTransaction();
        m_inspector.clearEdit();
    }
    else if (decision.cancel)
        m_document.cancelUndoTransaction();
    return phase;
}

void drawEditorPropertyGroups(EditorPropertyContext& context, const std::vector<EditorPropertyGroup>& groups)
{
    bool firstGroup = true;
    for (const EditorPropertyGroup& group : groups)
    {
        if (!firstGroup)
            ImGui::Separator();
        firstGroup = false;

        ImGui::TextUnformatted(group.label.c_str());
        ImGui::Separator();
        for (const std::unique_ptr<EditorProperty>& property : group.properties)
            property->drawWithState(context);
    }
}
}  // namespace editor
