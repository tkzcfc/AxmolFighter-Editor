#include "scene/node_editors/SceneNodeEditorUtils.h"

#include "editor_properties/EditorProperty.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include "ui/widgets/AssetDrop.h"

#include <algorithm>
#include <cfloat>
#include <utility>

namespace editor
{
std::string jsonStringOr(const rapidjson::Value& object, const char* key, const std::string& fallback)
{
    if (!object.IsObject() || !object.HasMember(key) || !object[key].IsString())
        return fallback;
    return object[key].GetString();
}

float jsonNumberOr(const rapidjson::Value& object, const char* key, float fallback)
{
    if (!object.IsObject() || !object.HasMember(key) || !object[key].IsNumber())
        return fallback;
    return object[key].GetFloat();
}

bool jsonBoolOr(const rapidjson::Value& object, const char* key, bool fallback)
{
    if (!object.IsObject() || !object.HasMember(key) || !object[key].IsBool())
        return fallback;
    return object[key].GetBool();
}

SceneColor jsonColorOr(const rapidjson::Value& object, const char* key, SceneColor fallback)
{
    if (!object.IsObject() || !object.HasMember(key) || !object[key].IsObject())
        return fallback;

    const rapidjson::Value& value = object[key];
    fallback.r = jsonNumberOr(value, "r", fallback.r);
    fallback.g = jsonNumberOr(value, "g", fallback.g);
    fallback.b = jsonNumberOr(value, "b", fallback.b);
    fallback.a = jsonNumberOr(value, "a", fallback.a);
    return fallback;
}

namespace
{
bool assignAssetDrop(SceneDocument& document,
                     std::initializer_list<AssetKind> allowedKinds,
                     const std::function<void(const AssetDragPayload&)>& assign)
{
    if (!ImGui::BeginDragDropTarget())
        return false;

    bool changed = false;
    if (const auto* asset = acceptAssetDrop();
        asset && std::find(allowedKinds.begin(), allowedKinds.end(), asset->kind) != allowedKinds.end() &&
        document.beginUndoTransaction())
    {
        assign(*asset);
        document.markDirty();
        document.commitUndoTransaction();
        changed = true;
    }
    ImGui::EndDragDropTarget();
    return changed;
}
}  // namespace

bool editVec2(SceneDocument& document, SceneNodeInspectorState& inspector, const std::string& key, const char* label, SceneVec2& value)
{
    float data[2] = {value.x, value.y};
    InspectorPropertyEdit edit(document, inspector, key);
    const bool changed = ImGui::DragFloat2(label, data) && edit.canWrite();
    if (changed)
    {
        value.x = data[0];
        value.y = data[1];
    }
    edit.finish(changed);
    return changed;
}

bool editSize(SceneDocument& document, SceneNodeInspectorState& inspector, const std::string& key, const char* label, SceneSize& value)
{
    float data[2] = {value.width, value.height};
    InspectorPropertyEdit edit(document, inspector, key);
    const bool changed = ImGui::DragFloat2(label, data) && edit.canWrite();
    if (changed)
    {
        value.width = std::max(0.0f, data[0]);
        value.height = std::max(0.0f, data[1]);
    }
    edit.finish(changed);
    return changed;
}

bool editSizeWithPolicy(SceneDocument& document,
                        SceneNodeInspectorState& inspector,
                        const std::string& key,
                        const char* label,
                        SceneSize& value,
                        const SceneNodeSizeEditPolicy& policy)
{
    ImGui::TextUnformatted(label);
    ImGui::PushID(key.c_str());

    auto editAxis = [&](const char* axisLabel, const std::string& axisKey, float& axisValue, bool editable) {
        bool changed = false;
        if (!editable)
            ImGui::BeginDisabled();

        if (editable)
        {
            InspectorPropertyEdit edit(document, inspector, axisKey);
            float draft = axisValue;
            changed = ImGui::DragFloat(axisLabel, &draft) && edit.canWrite();
            if (changed)
                axisValue = std::max(0.0f, draft);
            edit.finish(changed);
        }
        else
        {
            float displayValue = axisValue;
            ImGui::InputFloat(axisLabel, &displayValue, 0.0f, 0.0f, "%.3f", ImGuiInputTextFlags_ReadOnly);
        }

        if (!editable)
        {
            ImGui::EndDisabled();
            if (!policy.reason.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", policy.reason.c_str());
        }
        return changed;
    };

    const bool widthChanged = editAxis("Width", key + ".width", value.width, policy.widthEditable);
    const bool heightChanged = editAxis("Height", key + ".height", value.height, policy.heightEditable);
    ImGui::PopID();
    return widthChanged || heightChanged;
}

bool editFloat(SceneDocument& document, SceneNodeInspectorState& inspector, const std::string& key, const char* label, float& value)
{
    InspectorPropertyEdit edit(document, inspector, key);
    float draft = value;
    const bool changed = ImGui::InputFloat(label, &draft) && edit.canWrite();
    if (changed)
        value = draft;
    edit.finish(changed);
    return changed;
}

bool editIntRange(SceneDocument& document,
                  SceneNodeInspectorState& inspector,
                  const std::string& key,
                  const char* label,
                  int& value,
                  int minValue,
                  int maxValue)
{
    InspectorPropertyEdit edit(document, inspector, key);
    int draft = value;
    const bool changed = ImGui::DragInt(label, &draft, 1.0f, minValue, maxValue) && edit.canWrite();
    if (changed)
        value = std::clamp(draft, minValue, maxValue);
    edit.finish(changed);
    return changed;
}

bool editBool(SceneDocument& document, const char* label, bool& value)
{
    bool draft = value;
    if (!ImGui::Checkbox(label, &draft) || !document.beginUndoTransaction())
        return false;
    value = draft;
    document.markDirty();
    document.commitUndoTransaction();
    return true;
}

bool editString(SceneDocument& document, SceneNodeInspectorState& inspector, const std::string& key, const char* label, std::string& value)
{
    InspectorPropertyEdit edit(document, inspector, key);
    std::string draft = value;
    const bool changed = ImGui::InputText(label, &draft) && edit.canWrite();
    if (changed)
        value = std::move(draft);
    edit.finish(changed);
    return changed;
}

bool editMultilineString(SceneDocument& document,
                         SceneNodeInspectorState& inspector,
                         const std::string& key,
                         const char* label,
                         std::string& value)
{
    ImGui::TextUnformatted(label);
    InspectorPropertyEdit edit(document, inspector, key);
    std::string draft = value;
    const bool changed = ImGui::InputTextMultiline(("##" + key).c_str(), &draft, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 4.0f)) && edit.canWrite();
    if (changed)
        value = std::move(draft);
    edit.finish(changed);
    return changed;
}

bool editColor(SceneDocument& document, SceneNodeInspectorState& inspector, const std::string& key, const char* label, SceneColor& value)
{
    float data[4] = {value.r, value.g, value.b, value.a};
    InspectorPropertyEdit edit(document, inspector, key);
    const bool changed = ImGui::ColorEdit4(label, data) && edit.canWrite();
    if (changed)
    {
        value.r = data[0];
        value.g = data[1];
        value.b = data[2];
        value.a = data[3];
    }
    edit.finish(changed);
    return changed;
}

bool editStringCombo(SceneDocument& document,
                     const char* label,
                     std::string& value,
                     const char* const* items,
                     int itemCount)
{
    int selected = 0;
    for (int index = 0; index < itemCount; ++index)
    {
        if (value == items[index])
        {
            selected = index;
            break;
        }
    }

    if (!ImGui::Combo(label, &selected, items, itemCount) || !document.beginUndoTransaction())
        return false;

    value = items[selected];
    document.markDirty();
    document.commitUndoTransaction();
    return true;
}

bool drawAssetReference(SceneDocument& document,
                        SceneNodeInspectorState& inspector,
                        const std::string& key,
                        const char* label,
                        std::string& target,
                        std::initializer_list<AssetKind> allowedKinds,
                        const std::function<void(const AssetDragPayload&)>& assign)
{
    const bool changed = editString(document, inspector, key, label, target);
    assignAssetDrop(document, allowedKinds, assign);
    return changed;
}
}  // namespace editor
