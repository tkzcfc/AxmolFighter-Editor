#include "features/combat/ui/BoxInspector.h"

#include "ui/widgets/AssetDrop.h"
#include "features/combat/session/BoxEditorSessionService.h"
#include "core/EditorContext.h"
#include "core/ShortcutRouting.h"
#include "documents/BoxDocument.h"
#include "framework/documents/DocumentRegistry.h"
#include "features/combat/session/BoxEditActions.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace editor
{
namespace
{
struct InspectorFrame
{
    BoxDocument& document;
    BoxEditorSessionService& session;
    BoxEditActions& actions;
};

std::string frameHint(const BoxEditorSessionService& session, std::int32_t timeMs, std::int32_t durationMs)
{
    if (!session.preview().isAni() || session.preview().frameBoundaries().size() < 2 || durationMs <= 0)
        return "Frame —";
    const auto& boundaries = session.preview().frameBoundaries();
    const auto it = std::upper_bound(boundaries.begin(), boundaries.end(), timeMs);
    const std::size_t index = static_cast<std::size_t>(std::max<std::ptrdiff_t>(0, (it - boundaries.begin()) - 1));
    return "Frame " + std::to_string(std::min(index + 1, boundaries.size() - 1));
}

void drawDuration(InspectorFrame frame)
{
    int duration = frame.document.data().duration;
    if (ImGui::InputInt("Duration (ms)", &duration))
    {
        frame.actions.setDuration(duration);
        frame.session.setPlayheadMs(frame.session.playheadMs());
    }
}

void commitPreview(InspectorFrame frame, const ProjectSettings& settings)
{
    frame.document.markDirty();
    frame.document.commitEditTransaction();
    frame.session.refresh(settings);
}

void drawPreviewType(InspectorFrame frame, const ProjectSettings& settings)
{
    auto& preview = frame.document.data().preview;
    const char* kinds[] = {"None", "ANI", "Spine"};
    int index = preview.kind == BoxPreviewKind::Ani ? 1 : preview.kind == BoxPreviewKind::Spine ? 2 : 0;
    if (!ImGui::Combo("Type", &index, kinds, IM_ARRAYSIZE(kinds)))
        return;

    if (!frame.document.beginEditTransaction())
        return;
    preview = {};
    preview.kind = index == 1 ? BoxPreviewKind::Ani : index == 2 ? BoxPreviewKind::Spine : BoxPreviewKind::None;
    commitPreview(frame, settings);
    frame.session.setPlayheadMs(frame.session.playheadMs());
}

void drawPreviewPath(InspectorFrame frame, const ProjectSettings& settings, const char* label, std::string& path)
{
    if (ImGui::InputText(label, &path))
    {
        frame.document.markDirty();
        frame.session.refresh(settings);
        frame.session.setPlayheadMs(frame.session.playheadMs());
    }
}

void applyPreviewAsset(InspectorFrame frame, const ProjectSettings& settings, const AssetDragPayload& asset)
{
    if (asset.kind != AssetKind::FrameAnimation && asset.kind != AssetKind::Spine)
        return;

    auto& preview = frame.document.data().preview;
    if (!frame.document.beginEditTransaction())
        return;
    preview.kind = asset.kind == AssetKind::Spine ? BoxPreviewKind::Spine : BoxPreviewKind::Ani;
    preview.path = asset.relativePath;
    preview.atlasPath = asset.kind == AssetKind::Spine ? asset.atlasPath : "";
    preview.animation.clear();
    commitPreview(frame, settings);

    // The initial Spine animation is a separate undo step after loading the asset.
    if (preview.kind == BoxPreviewKind::Spine && !frame.session.preview().spineAnimations().empty())
    {
        if (!frame.document.beginEditTransaction())
            return;
        preview.animation = frame.session.preview().spineAnimations().front();
        commitPreview(frame, settings);
    }
    frame.session.setPlayheadMs(frame.session.playheadMs());
}

void drawPreviewDropTarget(InspectorFrame frame, const ProjectSettings& settings)
{
    if (!ImGui::BeginDragDropTarget())
        return;
    if (const auto* asset = acceptAssetDrop())
        applyPreviewAsset(frame, settings, *asset);
    ImGui::EndDragDropTarget();
}

void drawSpineAnimation(InspectorFrame frame, const ProjectSettings& settings)
{
    auto& selected = frame.document.data().preview.animation;
    if (!ImGui::BeginCombo("Animation", selected.empty() ? "Select animation" : selected.c_str()))
        return;

    bool changed = false;
    for (const auto& animation : frame.session.preview().spineAnimations())
    {
        if (ImGui::Selectable(animation.c_str(), animation == selected) && frame.document.beginEditTransaction())
        {
            selected = animation;
            changed = true;
        }
    }
    ImGui::EndCombo();

    // Refreshing the preview can replace the animation list being displayed.
    if (changed)
    {
        commitPreview(frame, settings);
        frame.session.setPlayheadMs(frame.session.playheadMs());
    }
}

void drawPreview(InspectorFrame frame, const ProjectSettings& settings)
{
    auto& [document, session, actions] = frame;
    ImGui::SeparatorText("Preview");
    drawPreviewType(frame, settings);
    drawPreviewPath(frame, settings, "Asset Path", document.data().preview.path);
    drawPreviewDropTarget(frame, settings);
    if (document.data().preview.kind == BoxPreviewKind::Spine)
    {
        drawPreviewPath(frame, settings, "Atlas Path", document.data().preview.atlasPath);
        drawSpineAnimation(frame, settings);
    }

    const bool canMatch = session.preview().isLoaded() && session.preview().durationMs() > 0;
    ImGui::BeginDisabled(!canMatch);
    if (ImGui::Button("Match Box Duration to Preview") && document.beginEditTransaction())
    {
        actions.setDuration(session.preview().durationMs());
        document.commitEditTransaction();
        session.setPlayheadMs(session.playheadMs());
    }
    ImGui::EndDisabled();
    if (!session.previewError().empty())
        ImGui::TextColored(ImVec4(0.95f, 0.32f, 0.27f, 1.0f), "%s", session.previewError().c_str());
}

void drawTracks(InspectorFrame frame)
{
    auto& [document, session, actions] = frame;
    if (ImGui::Button("Add Track"))
        actions.addTrack();
    ImGui::SameLine();
    if (ImGui::Button("Add Event"))
        actions.addEvent();

    ImGui::SeparatorText("Tracks");
    const auto& tracks = document.data().tracks;
    for (int index = 0; index < static_cast<int>(tracks.size()); ++index)
    {
        ImGui::PushID(index);
        if (ImGui::Selectable(tracks[index].name.c_str(), session.selectedTrack == index))
            actions.selectTrack(index);
        ImGui::PopID();
    }
}

void drawTrackFields(BoxDocument& document, int trackIndex)
{
    BoxTrack& track = document.data().tracks[trackIndex];
    ImGui::SeparatorText("Selected Track");
    if (ImGui::InputText("Name", &track.name))
        document.markDirty();
    const char* kinds[] = {"attack", "damage", "hitbox"};
    int kindIndex = track.kind == "attack" ? 0 : track.kind == "damage" ? 1 : 2;
    if (ImGui::Combo("Kind", &kindIndex, kinds, IM_ARRAYSIZE(kinds)))
    {
        track.kind = kinds[kindIndex];
        document.markDirty();
    }
}

void drawTrackActions(InspectorFrame frame)
{
    auto& [document, session, actions] = frame;
    if (ImGui::Button("Duplicate Track"))
        actions.duplicateTrack();
    ImGui::SameLine();
    if (ImGui::Button("Copy Track"))
        session.setTrackClipboard(document.data().tracks[session.selectedTrack]);
    ImGui::SameLine();
    if (ImGui::Button("Paste Track"))
        actions.pasteTrack();
}

void drawKeyActions(InspectorFrame frame, int& shiftKeysMs)
{
    auto& [document, session, actions] = frame;
    ImGui::Text("Keys: %zu", document.data().tracks[session.selectedTrack].keys.size());
    ImGui::SameLine();
    if (ImGui::Button("Add Key at Playhead") && document.data().duration > 0)
        actions.addKey();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    ImGui::InputInt("##ShiftKeysMs", &shiftKeysMs);
    ImGui::SameLine();
    if (ImGui::Button("Shift Keys") && !document.data().tracks[session.selectedTrack].keys.empty())
    {
        actions.shiftKeys(shiftKeysMs);
        shiftKeysMs = 0;
    }

    if (ImGui::Button("Paste Key at Playhead"))
        actions.pasteKey(session.selectedTrack);
}

void drawKeys(InspectorFrame frame)
{
    auto& [document, session, actions] = frame;
    const auto& keys = document.data().tracks[session.selectedTrack].keys;
    for (int index = 0; index < static_cast<int>(keys.size()); ++index)
    {
        ImGui::PushID(index);
        const BoxKey& key = keys[index];
        const std::string label = std::string(key.box ? "◆ " : "◇ ") + std::to_string(key.timeMs) + " ms";
        if (ImGui::Selectable(label.c_str(), session.selectedKey == index))
            actions.selectKey(session.selectedTrack, index);
        ImGui::PopID();
    }
}

bool drawKeyTime(InspectorFrame frame)
{
    auto& [document, session, actions] = frame;
    BoxKey key = document.data().tracks[session.selectedTrack].keys[session.selectedKey];
    ImGui::SeparatorText("Selected Key");
    int timeMs = key.timeMs;
    if (ImGui::InputInt("Time (ms)", &timeMs))
    {
        key.timeMs = timeMs;
        actions.moveKey(session.selectedTrack, session.selectedKey, key);
        return true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", frameHint(session, key.timeMs, document.data().duration).c_str());
    return false;
}

bool drawKeyBoxActions(InspectorFrame frame)
{
    auto& [document, session, actions] = frame;
    const int track = session.selectedTrack;
    const int key = session.selectedKey;
    if (!document.data().tracks[track].keys[key].box)
    {
        if (ImGui::Button("Create Default Box"))
            actions.createKeyBox(track, key);
        ImGui::SameLine();
        if (ImGui::Button("Copy Null Key"))
            session.setKeyClipboard(document.data().tracks[track].keys[key]);
        return false;
    }

    if (ImGui::Button("Set Null"))
        actions.clearKey(track, key);
    ImGui::SameLine();
    if (ImGui::Button("Copy Key"))
        session.setKeyClipboard(document.data().tracks[track].keys[key]);
    return document.data().tracks[track].keys[key].box.has_value();
}

void drawEvents(InspectorFrame frame)
{
    auto& [document, session, actions] = frame;
    ImGui::SeparatorText("Events");
    const auto& events = document.data().events;
    for (int index = 0; index < static_cast<int>(events.size()); ++index)
    {
        ImGui::PushID(index);
        const BoxEvent& event = events[index];
        const std::string label = std::to_string(event.timeMs) + " ms  " + event.type;
        if (ImGui::Selectable(label.c_str(), session.selectedEvent == index))
            actions.selectEvent(index);
        ImGui::PopID();
    }
}

void drawEventFields(InspectorFrame frame)
{
    auto& [document, session, actions] = frame;
    if (session.selectedEvent < 0 || session.selectedEvent >= static_cast<int>(document.data().events.size()))
        return;
    int time = document.data().events[session.selectedEvent].timeMs;
    if (ImGui::InputInt("Event Time (ms)", &time))
        actions.setEventTime(time);
    BoxEvent& event = document.data().events[session.selectedEvent];
    ImGui::SameLine();
    ImGui::TextDisabled("%s", frameHint(session, event.timeMs, document.data().duration).c_str());
    if (ImGui::InputText("Event Type", &event.type))
        document.markDirty();
    if (ImGui::InputText("Event Value", &event.value))
        document.markDirty();
}
}  // namespace

void BoxInspector::cancelActiveEdit(DocumentRegistry& registry)
{
    if (m_activePropertyEditDocumentId)
    {
        if (auto* document = dynamic_cast<BoxDocument*>(registry.findById(m_activePropertyEditDocumentId));
            document && document->transactionGeneration() == m_transactionGeneration)
            document->cancelEditTransaction();
    }
    m_activePropertyEdit.clear();
    m_activePropertyEditDocumentId = {};
}

bool BoxInspector::beginPropertyEdit(BoxDocument& document, const char* key)
{
    if (!m_activePropertyEdit.empty())
        return m_activePropertyEditDocumentId == document.documentId() && m_activePropertyEdit == key;
    if (!ImGui::IsItemActivated() || !document.documentId() || !document.beginEditTransaction())
        return false;
    m_activePropertyEdit = key;
    m_activePropertyEditDocumentId = document.documentId();
    m_transactionGeneration = document.transactionGeneration();
    return true;
}

void BoxInspector::finishPropertyEdit(BoxDocument& document, bool changed)
{
    if (changed)
        document.markDirty();
    if (ImGui::IsItemActive())
        return;
    if (ImGui::IsItemDeactivatedAfterEdit() || changed)
        document.commitEditTransaction();
    else
        document.cancelEditTransaction();
    m_activePropertyEdit.clear();
    m_activePropertyEditDocumentId = {};
}

void BoxInspector::drawBoxProperties(BoxDocument& document, int trackIndex, int keyIndex)
{
    const auto box = [&]() -> CombatBox& { return *document.data().tracks[trackIndex].keys[keyIndex].box; };
    const Vec3i pos = box().pos;
    int values[3] = {pos.x, pos.y, pos.z};
    const bool positionChanged = ImGui::DragInt3("Position", values);
    if (beginPropertyEdit(document, "Position"))
    {
        if (positionChanged)
            box().pos = {values[0], values[1], values[2]};
        finishPropertyEdit(document, positionChanged);
    }

    const Vec3i size = box().size;
    int sizes[3] = {size.x, size.y, size.z};
    const bool sizeChanged = ImGui::DragInt3("Size", sizes);
    if (beginPropertyEdit(document, "Size"))
    {
        if (sizeChanged)
            box().size = {std::max(1, sizes[0]), std::max(1, sizes[1]), std::max(1, sizes[2])};
        finishPropertyEdit(document, sizeChanged);
    }
}

void BoxInspector::draw(EditorContext& context, BoxDocument& document)
{
    if (m_activePropertyEditDocumentId && (m_activePropertyEditDocumentId != document.documentId() ||
        m_transactionGeneration != document.transactionGeneration() || canRouteGestureCancel()))
    {
        cancelActiveEdit(context.documents());
        return;
    }
    auto session = context.services().get<BoxEditorSessionService>();
    if (!session)
        return;
    BoxEditActions actions(document, *session);
    InspectorFrame frame{document, *session, actions};
    ImGui::TextUnformatted("Combat Box");
    ImGui::Separator();
    drawDuration(frame);
    drawPreview(frame, context.settings());
    drawTracks(frame);
    bool propertiesDrawn = false;
    if (session->selectedTrack >= 0 && session->selectedTrack < static_cast<int>(document.data().tracks.size()))
    {
        drawTrackFields(document, session->selectedTrack);
        drawTrackActions(frame);
        drawKeyActions(frame, session->shiftKeysMs);
        drawKeys(frame);
        const auto keyCount = document.data().tracks[session->selectedTrack].keys.size();
        if (session->selectedKey >= 0 && session->selectedKey < static_cast<int>(keyCount))
        {
            if (drawKeyTime(frame))
            {
                cancelActiveEdit(context.documents());
                return;
            }
            if (drawKeyBoxActions(frame))
            {
                propertiesDrawn = true;
                drawBoxProperties(document, session->selectedTrack, session->selectedKey);
            }
        }
    }
    if (!propertiesDrawn && m_activePropertyEditDocumentId)
        cancelActiveEdit(context.documents());
    drawEvents(frame);
    drawEventFields(frame);
}
}  // namespace editor
