#include "modules/BoxTimelineModule.h"

#include "features/combat/session/BoxEditorSessionService.h"
#include "core/EditorContext.h"
#include "core/ShortcutRouting.h"
#include "documents/BoxDocument.h"
#include "framework/documents/DocumentRegistry.h"
#include "features/combat/session/BoxEditActions.h"
#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

namespace editor
{
namespace
{
void drawDiamond(ImDrawList& drawList, const ImVec2& center, float radius, ImU32 color, bool filled)
{
    const std::array<ImVec2, 4> points = {
        ImVec2(center.x, center.y - radius), ImVec2(center.x + radius, center.y),
        ImVec2(center.x, center.y + radius), ImVec2(center.x - radius, center.y)};
    if (filled)
        drawList.AddConvexPolyFilled(points.data(), static_cast<int>(points.size()), color);
    drawList.AddPolyline(points.data(), static_cast<int>(points.size()), color, ImDrawFlags_Closed, 1.5f);
}

bool isKeyHit(const ImVec2& mouse, float x, float y)
{
    return std::abs(mouse.x - x) <= 9.0f && std::abs(mouse.y - y) <= 11.0f;
}

int nextNiceStep(int step)
{
    step = std::max(step, 1);
    int magnitude = 1;
    while (magnitude <= step / 10)
        magnitude *= 10;
    const int residue = step / magnitude;
    if (residue < 2)
        return 2 * magnitude;
    if (residue < 5)
        return 5 * magnitude;
    return 10 * magnitude;
}

// 间距不够时逐级放大到 1、2、5、10……，避免刻度或数字挤在一起。
int chooseStep(float pixelsPerUnit, float minPixels)
{
    int step = 1;
    if (pixelsPerUnit <= 0.0f)
        return step;
    while (static_cast<float>(step) * pixelsPerUnit < minPixels && step < 100000000)
        step = nextNiceStep(step);
    return step;
}

std::int32_t snapTime(const BoxEditorSessionService& session, std::int32_t value)
{
    const auto* document = session.document();
    if (!document)
        return value;

    const std::int32_t duration = document->data().duration;
    if (duration <= 0)
        return 0;
    if (!session.preview().isAni() || !session.preview().isLoaded() || session.preview().durationMs() <= 0)
        return std::clamp(value, 0, duration - 1);

    std::int32_t best = std::clamp(value, 0, duration - 1);
    std::int32_t bestDistance = std::abs(best - value);
    for (std::int32_t boundary : session.preview().frameBoundaries())
    {
        if (boundary >= duration)
            continue;
        const std::int32_t distance = std::abs(boundary - value);
        if (distance < bestDistance)
        {
            best = boundary;
            bestDistance = distance;
        }
    }
    return std::clamp(best, 0, duration - 1);
}

struct PlayheadBadge
{
    float x;
    std::string label;
    ImVec2 min;
    ImVec2 max;
};

struct TimelineArea
{
    ImDrawList& drawList;
    ImVec2 min;
    ImVec2 max;
    float width;
    std::int32_t duration;

    float timeToX(std::int32_t timeMs) const
    {
        return min.x + width * static_cast<float>(timeMs) / static_cast<float>(std::max(1, duration));
    }

    std::int32_t mouseTime() const
    {
        return static_cast<std::int32_t>(std::lround((ImGui::GetIO().MousePos.x - min.x) / width * duration));
    }

    std::int32_t seekTime() const { return std::clamp(mouseTime(), 0, std::max(0, duration - 1)); }
    float centerY() const { return (min.y + max.y) * 0.5f; }
};

PlayheadBadge layoutPlayhead(const TimelineArea& ruler, std::int32_t playheadMs)
{
    const float playheadX = ruler.timeToX(playheadMs);
    const std::string playheadLabel = std::to_string(playheadMs);
    const ImVec2 playheadTextSize = ImGui::CalcTextSize(playheadLabel.c_str());
    const float badgeWidth = playheadTextSize.x + 8.0f;
    const float badgeHeight = playheadTextSize.y + 2.0f;
    float badgeX = playheadX + 5.0f;
    if (badgeX + badgeWidth > ruler.max.x - 2.0f)
        badgeX = std::max(ruler.min.x + 1.0f, playheadX - badgeWidth - 4.0f);
    const ImVec2 badgeMin(badgeX, ruler.min.y + 1.0f);
    const ImVec2 badgeMax(badgeX + badgeWidth, badgeMin.y + badgeHeight);
    return {playheadX, playheadLabel, badgeMin, badgeMax};
}

void drawRulerTicks(const TimelineArea& ruler, const PlayheadBadge& badge)
{
    const float pixelsPerMs = ruler.width / static_cast<float>(std::max(1, ruler.duration));
    const int minorStep = chooseStep(pixelsPerMs, 6.0f);
    int majorStep = minorStep;
    while (static_cast<float>(majorStep) * pixelsPerMs < 44.0f && majorStep <= std::max(ruler.duration, 1))
        majorStep = nextNiceStep(majorStep);

    const auto labelFits = [&](float textX, const std::string& text) {
        const float textWidth = ImGui::CalcTextSize(text.c_str()).x;
        if (textX < badge.max.x + 2.0f && textX + textWidth > badge.min.x - 2.0f)
            return false;
        return textX + textWidth < ruler.max.x - 1.0f;
    };
    for (std::int32_t time = 0;;)
    {
        const float x = ruler.timeToX(time);
        const bool atEnd = time == ruler.duration;
        const bool major = majorStep > 0 && time % majorStep == 0;
        const float gapFromMajor = static_cast<float>(time % majorStep) * pixelsPerMs;
        if (!major && !atEnd)
        {
            ruler.drawList.AddLine(ImVec2(x, ruler.max.y - 6.0f), ImVec2(x, ruler.max.y),
                                   IM_COL32(110, 116, 128, 200));
        }
        else
        {
            ruler.drawList.AddLine(ImVec2(x, ruler.min.y + 16.0f), ImVec2(x, ruler.max.y),
                                   IM_COL32(168, 174, 186, 230));
            const std::string label = std::to_string(time);
            if ((major || gapFromMajor >= 28.0f) && labelFits(x + 3.0f, label))
                ruler.drawList.AddText(ImVec2(x + 3.0f, ruler.min.y + 1.0f), IM_COL32(190, 195, 205, 230),
                                       label.c_str());
        }
        if (atEnd)
            break;
        std::int32_t next = time + minorStep;
        if (next > ruler.duration)
            next = ruler.duration;
        time = next;
    }
}

void drawRulerMarkers(const TimelineArea& ruler, const BoxEditorSessionService& session, const BoxData& data)
{
    if (session.preview().isAni() && session.preview().isLoaded())
    {
        for (std::int32_t boundary : session.preview().frameBoundaries())
        {
            if (boundary > ruler.duration)
                continue;
            const float x = ruler.timeToX(boundary);
            ruler.drawList.AddLine(ImVec2(x, ruler.min.y), ImVec2(x, ruler.max.y), IM_COL32(120, 160, 210, 80));
        }
    }
    for (std::size_t eventIndex = 0; eventIndex < data.events.size(); ++eventIndex)
    {
        const BoxEvent& event = data.events[eventIndex];
        const float x = ruler.timeToX(event.timeMs);
        const bool selected = session.selectedEvent == static_cast<int>(eventIndex);
        const ImU32 color = selected ? IM_COL32(255, 235, 80, 255) : IM_COL32(240, 180, 60, 220);
        ruler.drawList.AddLine(ImVec2(x, ruler.min.y + 4.0f), ImVec2(x, ruler.max.y), color, 2.0f);
    }
}

void drawPlayhead(const TimelineArea& ruler, const PlayheadBadge& badge)
{
    ruler.drawList.AddLine(ImVec2(badge.x, ruler.min.y), ImVec2(badge.x, ruler.max.y),
                           IM_COL32(255, 70, 70, 255), 1.0f);
    ruler.drawList.AddTriangleFilled(ImVec2(badge.x - 4.5f, ruler.min.y), ImVec2(badge.x + 4.5f, ruler.min.y),
                                     ImVec2(badge.x, ruler.min.y + 7.0f), IM_COL32(255, 70, 70, 255));
    ruler.drawList.AddRectFilled(badge.min, badge.max, IM_COL32(48, 16, 16, 255));
    ruler.drawList.AddRect(badge.min, badge.max, IM_COL32(255, 90, 90, 255));
    ruler.drawList.AddText(ImVec2(badge.min.x + 4.0f, badge.min.y + 1.0f), IM_COL32(255, 228, 228, 255),
                           badge.label.c_str());
}

TimelineArea drawRuler(const BoxData& data, BoxEditorSessionService& session, BoxEditActions& actions)
{
    ImGui::TableNextRow();
    ImGui::TableSetColumnIndex(0);
    ImGui::TextDisabled("Time / Track");
    ImGui::TableSetColumnIndex(1);
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const ImVec2 min = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("BoxTimelineRuler", ImVec2(width, 26.0f), ImGuiButtonFlags_MouseButtonLeft);
    const ImVec2 max = ImGui::GetItemRectMax();
    const TimelineArea ruler{*ImGui::GetWindowDrawList(), min, max, width, data.duration};
    ruler.drawList.AddRectFilled(min, max, IM_COL32(35, 39, 46, 255));

    // 刻度避让和标尺上的播放头使用同一份位置，轨道则反映本次输入后的时间。
    const PlayheadBadge badge = layoutPlayhead(ruler, session.playheadMs());
    drawRulerTicks(ruler, badge);
    drawRulerMarkers(ruler, session, data);
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        session.setPlayheadMs(ruler.seekTime());
        actions.selectTrack(-1);
    }
    drawPlayhead(ruler, badge);
    return ruler;
}

void drawTrackRanges(const TimelineArea& area, const BoxTrack& track)
{
    const float rowCenterY = area.centerY();
    const ImU32 rangeColor = track.kind == "attack" ? IM_COL32(190, 50, 50, 72)
                           : track.kind == "hitbox" ? IM_COL32(200, 150, 30, 72)
                                                    : IM_COL32(50, 105, 190, 72);
    for (std::size_t keyIndex = 0; keyIndex < track.keys.size(); ++keyIndex)
    {
        const BoxKey& key = track.keys[keyIndex];
        if (!key.box)
            continue;
        const float x = area.timeToX(key.timeMs);
        const auto endTime = keyIndex + 1 < track.keys.size() ? track.keys[keyIndex + 1].timeMs : area.duration;
        const float endX = area.timeToX(endTime);
        area.drawList.AddRectFilled(ImVec2(x, rowCenterY - 3.0f), ImVec2(endX, rowCenterY + 3.0f), rangeColor);
    }
}

void drawTrack(const TimelineArea& area, const BoxTrack& track, const BoxEditorSessionService& session, int trackIndex)
{
    area.drawList.AddRectFilled(area.min, area.max, IM_COL32(31, 34, 40, 255));
    drawTrackRanges(area, track);
    const float rowCenterY = area.centerY();
    const float rowPlayheadX = area.timeToX(session.playheadMs());
    area.drawList.AddLine(ImVec2(rowPlayheadX, area.min.y), ImVec2(rowPlayheadX, area.max.y),
                          IM_COL32(255, 70, 70, 255), 1.0f);
    for (std::size_t keyIndex = 0; keyIndex < track.keys.size(); ++keyIndex)
    {
        const BoxKey& key = track.keys[keyIndex];
        const float x = area.timeToX(key.timeMs);
        const bool selected = session.selectedTrack == trackIndex && session.selectedKey == static_cast<int>(keyIndex);
        const ImU32 keyColor = selected ? IM_COL32(255, 235, 100, 255)
                             : key.box  ? IM_COL32(230, 235, 245, 255)
                                        : IM_COL32(165, 175, 190, 255);
        drawDiamond(area.drawList, ImVec2(x, rowCenterY), selected ? 7.0f : 5.5f, keyColor, key.box.has_value());
    }
}

int pickKey(const TimelineArea& area, const BoxTrack& track)
{
    // 重叠时先拾取最后绘制的键。
    for (int index = static_cast<int>(track.keys.size()) - 1; index >= 0; --index)
    {
        const float x = area.timeToX(track.keys[index].timeMs);
        if (isKeyHit(ImGui::GetIO().MousePos, x, area.centerY()))
            return index;
    }
    return -1;
}
}  // namespace

struct BoxTimelineEditor::Frame
{
    BoxDocument& document;
    BoxEditorSessionService& session;
    DocumentRegistry& registry;
    BoxEditActions actions{document, session};
};

struct BoxTimelineEditor::TrackRow
{
    int index;
    const BoxTrack& track;
    const TimelineArea& area;
};

void BoxTimelineEditor::draw(EditorContext& context, BoxDocument& document)
{
    onDocumentChanged(document.documentId(), context.documents());
    if (m_dragDocumentId && (canRouteGestureCancel() || !ImGui::IsMousePosValid() ||
        (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseReleased(ImGuiMouseButton_Left))))
        cancelDrag(context.documents());
    auto session = context.services().get<BoxEditorSessionService>();
    if (!session)
    {
        cancelDrag(context.documents());
        ImGui::TextDisabled("Box editor session is not available.");
        return;
    }

    Frame frame{document, *session, context.documents()};
    drawToolbar(frame);
    ImGui::Separator();
    if (ImGui::BeginChild("BoxTimelineRegion", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_HorizontalScrollbar))
        drawTable(frame);
    else
        cancelDrag(context.documents());
    ImGui::EndChild();
}

void BoxTimelineEditor::onDocumentChanged(DocumentId documentId, DocumentRegistry& registry)
{
    if (m_dragDocumentId)
    {
        auto* owner = dynamic_cast<BoxDocument*>(registry.findById(m_dragDocumentId));
        if (m_dragDocumentId != documentId || !owner || owner->transactionGeneration() != m_dragGeneration ||
            m_dragTrack < 0 || m_dragTrack >= static_cast<int>(owner->data().tracks.size()) ||
            m_dragKey < 0 || m_dragKey >= static_cast<int>(owner->data().tracks[m_dragTrack].keys.size()))
            cancelDrag(registry);
    }
    if (m_contextDocumentId && m_contextDocumentId != documentId)
        discardDocument(registry, m_contextDocumentId);
}

void BoxTimelineEditor::discardDocument(DocumentRegistry& registry, DocumentId id)
{
    if (m_dragDocumentId == id)
        cancelDrag(registry);
    if (m_contextDocumentId == id)
    {
        m_contextTrack = -1;
        m_contextKey = -1;
        m_contextDocumentId = {};
    }
}

void BoxTimelineEditor::cancelDrag(DocumentRegistry& registry)
{
    if (m_dragMode == DragMode::None)
        return;
    if (auto* document = dynamic_cast<BoxDocument*>(registry.findById(m_dragDocumentId));
        document && document->transactionGeneration() == m_dragGeneration)
        document->cancelEditTransaction();
    finishDrag();
}

void BoxTimelineEditor::drawToolbar(Frame& frame)
{
    auto& session = frame.session;
    const std::int32_t documentDuration = frame.document.data().duration;
    const bool canTransport = documentDuration > 0;
    ImGui::BeginDisabled(!canTransport);
    if (ImGui::Button("<"))
        session.stepFrame(-1);
    ImGui::SetItemTooltip("Previous Frame");
    ImGui::SameLine();
    if (ImGui::Button(session.isPlaying() ? "Pause" : "Play"))
        session.setPlaying(!session.isPlaying());
    ImGui::SameLine();
    if (ImGui::Button(">"))
        session.stepFrame(1);
    ImGui::SetItemTooltip("Next Frame");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::Text("%d / %d ms", session.playheadMs(), documentDuration);
    ImGui::SameLine();
    const bool canAddKey = frame.actions.canAddKey();
    ImGui::BeginDisabled(!canAddKey);
    if (ImGui::Button("Add Key at Playhead"))
        frame.actions.addKey();
    ImGui::EndDisabled();
    handleShortcuts(frame, canAddKey);
}

void BoxTimelineEditor::handleShortcuts(Frame& frame, bool canAddKey)
{
    const ImGuiIO& io = ImGui::GetIO();
    if (!canRouteFocusedPanelShortcut(ImGuiFocusedFlags_ChildWindows) ||
        io.KeyCtrl || io.KeyShift || io.KeyAlt || io.KeySuper ||
        m_dragMode != DragMode::None)
        return;

    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
        frame.session.stepFrame(-1);
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
        frame.session.stepFrame(1);
    if (ImGui::IsKeyPressed(ImGuiKey_K, false) && canAddKey)
        frame.actions.addKey();
}

void BoxTimelineEditor::drawTable(Frame& frame)
{
    if (!ImGui::BeginTable("BoxTimelineTable", 2, ImGuiTableFlags_SizingStretchProp))
    {
        cancelDrag(frame.registry);
        return;
    }

    ImGui::TableSetupColumn("TrackName", ImGuiTableColumnFlags_WidthFixed, 130.0f);
    ImGui::TableSetupColumn("TrackTimeline", ImGuiTableColumnFlags_WidthStretch);
    const BoxData& data = frame.document.data();
    const TimelineArea ruler = drawRuler(data, frame.session, frame.actions);
    for (std::size_t i = 0; i < data.tracks.size(); ++i)
    {
        const int index = static_cast<int>(i);
        const BoxTrack& track = data.tracks[i];
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::PushID(index);
        if (ImGui::Selectable(track.name.c_str(), frame.session.selectedTrack == index))
            frame.actions.selectTrack(index);
        ImGui::TextDisabled("%s", track.kind.c_str());
        ImGui::PopID();

        ImGui::TableSetColumnIndex(1);
        const ImVec2 min = ImGui::GetCursorScreenPos();
        ImGui::PushID(index);
        ImGui::InvisibleButton("BoxKeyTimelineRow", ImVec2(ruler.width, 30.0f),
                               ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        const ImVec2 max = ImGui::GetItemRectMax();
        const bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();

        const TimelineArea area{ruler.drawList, min, max, ruler.width, ruler.duration};
        const TrackRow row{index, track, area};
        drawTrack(area, track, frame.session, index);
        if (hovered)
            handleRowInput(frame, row);
        drawKeyContextMenu(frame, row);
        updateDrag(frame, row);
    }
    if (m_dragMode != DragMode::None && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
    {
        if (frame.document.documentId() == m_dragDocumentId)
        {
            if (auto* document = dynamic_cast<BoxDocument*>(frame.registry.findById(m_dragDocumentId));
                document && document->transactionGeneration() == m_dragGeneration)
                document->commitEditTransaction();
            finishDrag();
        }
        else
            cancelDrag(frame.registry);
    }
    ImGui::EndTable();
}

void BoxTimelineEditor::handleRowInput(Frame& frame, const TrackRow& row)
{
    const int hitKey = pickKey(row.area, row.track);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && m_dragMode == DragMode::None)
    {
        if (hitKey >= 0)
        {
            frame.actions.selectKey(row.index, hitKey);
            if (!frame.document.documentId() || !frame.document.beginEditTransaction())
                return;
            m_dragMode = DragMode::Key;
            m_dragDocumentId = frame.document.documentId();
            m_dragGeneration = frame.document.transactionGeneration();
            m_dragTrack = row.index;
            m_dragKey = hitKey;
            m_dragOriginalKey = row.track.keys[hitKey];
            m_dragStartMouseTime = row.area.mouseTime();
        }
        else
        {
            frame.actions.selectTrack(row.index);
            frame.session.setPlayheadMs(row.area.seekTime());
        }
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && hitKey >= 0)
    {
        m_contextDocumentId = frame.document.documentId();
        m_contextTrack = row.index;
        m_contextKey = hitKey;
        ImGui::PushID(row.index);
        ImGui::OpenPopup("BoxKeyContext");
        ImGui::PopID();
    }
}

void BoxTimelineEditor::drawKeyContextMenu(Frame& frame, const TrackRow& row)
{
    ImGui::PushID(row.index);
    if (ImGui::BeginPopup("BoxKeyContext"))
    {
        if (m_contextTrack == row.index && m_contextKey >= 0 && m_contextKey < static_cast<int>(row.track.keys.size()))
        {
            if (ImGui::MenuItem("Copy"))
                frame.session.setKeyClipboard(row.track.keys[m_contextKey]);
            ImGui::BeginDisabled(frame.document.isReadOnly());
            if (ImGui::MenuItem("Paste at Playhead", nullptr, false,
                                frame.session.hasKeyClipboard() && row.area.duration > 0))
                frame.actions.pasteKey(row.index);
            if (ImGui::MenuItem("Set Null"))
                frame.actions.clearKey(row.index, m_contextKey);
            if (ImGui::MenuItem("Delete"))
                frame.actions.deleteKey(row.index, m_contextKey);
            ImGui::EndDisabled();
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

void BoxTimelineEditor::updateDrag(Frame& frame, const TrackRow& row)
{
    if (m_dragMode != DragMode::Key || m_dragTrack != row.index || !ImGui::IsMouseDown(ImGuiMouseButton_Left) ||
        m_dragKey < 0 || m_dragKey >= static_cast<int>(row.track.keys.size()))
        return;

    const auto currentMouseTime = row.area.mouseTime();
    BoxKey moved = m_dragOriginalKey;
    moved.timeMs = snapTime(frame.session, m_dragOriginalKey.timeMs + currentMouseTime - m_dragStartMouseTime);
    frame.actions.moveKey(row.index, m_dragKey, std::move(moved));
    m_dragKey = frame.session.selectedKey;
}

void BoxTimelineEditor::finishDrag()
{
    m_dragMode = DragMode::None;
    m_dragDocumentId = {};
    m_dragTrack = -1;
    m_dragKey = -1;
}
}  // namespace editor
