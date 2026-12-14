#include "features/combat/ui/BoxEditor.h"

#include "2d/Sprite.h"
#include "2d/SpriteFrame.h"
#include "animation/AnimationPreviewController.h"
#include "animation/FrameGeometry.h"
#include "features/combat/session/BoxEditorSessionService.h"
#include "features/combat/ui/CombatBoxProjection.h"
#include "features/combat/domain/CombatBoxTypes.h"
#include "core/EditorContext.h"
#include "core/ShortcutRouting.h"
#include "documents/BoxDocument.h"
#include "framework/documents/DocumentRegistry.h"
#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>

namespace editor
{
namespace
{
float textureUvMax(int requested, int capacity)
{
    return capacity > 0 ? std::clamp(static_cast<float>(requested) / static_cast<float>(capacity), 0.0f, 1.0f) : 1.0f;
}

void drawSpinePreview(ImDrawList& drawList, const SceneCanvasFrame& canvas, AnimationPreviewController& preview)
{
    preview.renderSpine(canvas);
    ax::Sprite* sprite = preview.spineRenderSprite();
    if (!sprite || !sprite->getTexture())
        return;

    const float uMax =
        textureUvMax(preview.spineRenderTextureRequestedWidth(), preview.spineRenderTextureCapacityWidth());
    const float vMax =
        textureUvMax(preview.spineRenderTextureRequestedHeight(), preview.spineRenderTextureCapacityHeight());
    const ImVec2 uv0(0.0f, sprite->isFlippedY() ? vMax : 0.0f);
    const ImVec2 uv1(uMax, sprite->isFlippedY() ? 0.0f : vMax);
    drawList.AddImage(reinterpret_cast<ImTextureID>(sprite->getTexture()), canvas.canvasPos, canvas.canvasEnd,
                      uv0, uv1, IM_COL32_WHITE);
}

void drawPreview(ImDrawList& drawList, const SceneCanvasFrame& canvas, BoxEditorSessionService& session)
{
    AnimationPreviewController& preview = session.preview();
    if (ax::SpriteFrame* frame = preview.currentFrame())
    {
        const AnimationFrameData* frameData = preview.currentFrameData();
        if (!frameData)
            return;

        const auto corners = frameWorldCorners(*frameData, frame->getOriginalSizeInPixels());
        std::array<ImVec2, 4> screenCorners;
        for (std::size_t i = 0; i < corners.size(); ++i)
            screenCorners[i] = sceneWorldToScreen(canvas, corners[i]);
        const auto uvs = spriteFrameUvs(frame);
        drawList.AddImageQuad(reinterpret_cast<ImTextureID>(frame->getTexture()), screenCorners[0], screenCorners[1],
                              screenCorners[2], screenCorners[3], uvs[0], uvs[1], uvs[2], uvs[3], IM_COL32_WHITE);
        return;
    }

    if (preview.isSpine())
        drawSpinePreview(drawList, canvas, preview);
    if (!session.previewError().empty())
    {
        drawList.AddText(ImVec2(canvas.canvasPos.x + 12.0f, canvas.canvasPos.y + 12.0f),
                         IM_COL32(242, 115, 89, 255), session.previewError().c_str());
    }
}

ImU32 boxColor(const BoxTrack& track, bool fill)
{
    if (track.kind == "attack")
        return fill ? IM_COL32(235, 55, 55, 72) : IM_COL32(255, 75, 75, 235);
    if (track.kind == "hitbox")
        return fill ? IM_COL32(240, 180, 40, 72) : IM_COL32(255, 200, 60, 235);
    // damage
    return fill ? IM_COL32(55, 125, 240, 72) : IM_COL32(90, 160, 255, 235);
}

ImU32 withAlphaMultiplier(ImU32 color, float multiplier)
{
    ImVec4 rgba = ImGui::ColorConvertU32ToFloat4(color);
    rgba.w *= std::clamp(multiplier, 0.0f, 1.0f);
    return ImGui::ColorConvertFloat4ToU32(rgba);
}

const CombatBox* drawBoxes(ImDrawList& drawList,
                           const SceneCanvasFrame& canvas,
                           const BoxEditorSessionService& session,
                           const BoxData& data)
{
    const CombatBox* editableBox = nullptr;
    const auto playheadMs = session.playheadMs();
    const auto toScreen = [&canvas](const ImVec2& point) { return sceneWorldToScreen(canvas, point); };
    for (std::size_t trackIndex = 0; trackIndex < data.tracks.size(); ++trackIndex)
    {
        const BoxTrack& track = data.tracks[trackIndex];
        const BoxKey* key = resolveBoxKeyAt(track, playheadMs);
        if (!key || !key->box)
            continue;

        const auto keyIndex = key - track.keys.data();
        const bool selected = session.selectedTrack == static_cast<int>(trackIndex) && session.selectedKey == keyIndex;
        if (selected)
            editableBox = &*key->box;
        const float alpha = selected ? 1.0f : 0.25f;
        drawCombatBox(drawList, *key->box, toScreen, withAlphaMultiplier(boxColor(track, false), alpha),
                      withAlphaMultiplier(boxColor(track, true), alpha), selected);
    }
    return editableBox;
}

struct BoxHit
{
    bool positiveX;
    bool negativeX;
    bool positiveZ;
    bool negativeZ;
};

std::optional<BoxHit> hitTestFrontFace(const SceneCanvasFrame& canvas, const CombatBox& box, const ImVec2& mouse)
{
    const ProjectedCombatBox projected = projectCombatBox(box);
    const std::array<ImVec2, 4> corners = {
        sceneWorldToScreen(canvas, projected.FL), sceneWorldToScreen(canvas, projected.FR),
        sceneWorldToScreen(canvas, projected.FRT), sceneWorldToScreen(canvas, projected.FLT)};
    ImVec2 min = corners[0];
    ImVec2 max = corners[0];
    for (const ImVec2& corner : corners)
    {
        min.x = std::min(min.x, corner.x);
        min.y = std::min(min.y, corner.y);
        max.x = std::max(max.x, corner.x);
        max.y = std::max(max.y, corner.y);
    }
    const bool inside = mouse.x >= min.x && mouse.x <= max.x && mouse.y >= min.y && mouse.y <= max.y;
    if (!inside)
        return std::nullopt;

    // 小框可能同时命中相对的两条边，保留全部命中交给拖动逻辑决定优先级。
    constexpr float edgePixels = 8.0f;
    return BoxHit{std::abs(mouse.x - max.x) <= edgePixels, std::abs(mouse.x - min.x) <= edgePixels,
                  std::abs(mouse.y - min.y) <= edgePixels, std::abs(mouse.y - max.y) <= edgePixels};
}

void drawPreviewControls(BoxEditorSessionService& session, const BoxData& data)
{
    const AnimationPreviewController& preview = session.preview();
    const bool canStep = data.duration > 0;
    if (ImGui::Button("|<"))
        session.setPlayheadMs(0);
    ImGui::SameLine();
    ImGui::BeginDisabled(!canStep);
    if (ImGui::Button("<"))
        session.stepFrame(-1);
    ImGui::SetItemTooltip("Previous Frame");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(session.isPlaying() ? "Pause" : "Play"))
        session.setPlaying(!session.isPlaying());
    ImGui::SameLine();
    ImGui::BeginDisabled(!canStep);
    if (ImGui::Button(">"))
        session.stepFrame(1);
    ImGui::SetItemTooltip("Next Frame");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(">|"))
        session.setPlayheadMs(std::max(0, data.duration - 1));
    ImGui::SameLine();
    ImGui::Text("Time: %d / %d ms", session.playheadMs(), data.duration);
    ImGui::SameLine();
    if (preview.isAni())
        ImGui::TextDisabled("Frame %zu", preview.frameIndex() + 1);
    else if (preview.isSpine() && preview.isLoaded())
        ImGui::TextDisabled("Spine %d / %d ms", preview.timeMs(), preview.durationMs());
    else
        ImGui::TextDisabled("No preview");
}
}  // namespace

void BoxEditor::activateDocument(EditorContext& context, BoxDocument& document)
{
    const DocumentId id = document.documentId();
    if (m_documentId == id)
    {
        if (m_loadGeneration != document.loadGeneration())
        {
            m_drag.cancel(context.documents());
            m_inspector.cancelActiveEdit(context.documents());
            m_loadGeneration = document.loadGeneration();
        }
        return;
    }

    reset(context.documents());
    if (id)
    {
        const auto saved = m_viewStates.find(id);
        if (saved != m_viewStates.end())
            m_viewState = saved->second;
    }
    m_documentId = id;
    m_loadGeneration = document.loadGeneration();
}

void BoxEditor::reset(DocumentRegistry& registry)
{
    if (m_documentId)
        m_viewStates[m_documentId] = m_viewState;
    m_drag.cancel(registry);
    m_inspector.cancelActiveEdit(registry);
    m_viewState = {};
    m_documentId = {};
}

void BoxEditor::discardDocument(DocumentRegistry& registry, DocumentId id)
{
    if (m_documentId == id)
        reset(registry);
    m_viewStates.erase(id);
}

void BoxEditor::beginFrame(DocumentRegistry& registry)
{
    // A hidden panel cannot observe release or deactivation.
    if (!m_canvasDrawn)
        m_drag.cancel(registry);
    if (!m_inspectorDrawn)
        m_inspector.cancelActiveEdit(registry);
    m_canvasDrawn = false;
    m_inspectorDrawn = false;
}

void BoxEditor::drawContent(EditorContext& context, BoxDocument& document)
{
    auto session = context.services().get<BoxEditorSessionService>();
    if (!session)
    {
        ImGui::TextDisabled("Box editor session is not available.");
        return;
    }

    m_canvasDrawn = true;
    drawPreviewControls(*session, document.data());
    const float canvasHeight = std::max(120.0f, ImGui::GetContentRegionAvail().y);
    drawCanvas(context.documents(), *session, document, canvasHeight);
}

void BoxEditor::drawCanvas(DocumentRegistry& registry, BoxEditorSessionService& session, BoxDocument& document, float height)
{
    if (!ImGui::BeginChild("BoxCanvas", ImVec2(0.0f, height), true,
                           ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
    {
        m_drag.cancel(registry);
        ImGui::EndChild();
        return;
    }

    ImVec2 canvasSize = ImGui::GetContentRegionAvail();
    canvasSize.x = std::max(1.0f, canvasSize.x);
    canvasSize.y = std::max(1.0f, canvasSize.y);
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("BoxCanvasHit", canvasSize,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    const bool hovered = ImGui::IsItemHovered();
    const bool canvasActive = ImGui::IsItemActive();
    SceneCanvasFrame canvas{canvasPos,
                            {canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y},
                            canvasSize,
                            {canvasPos.x + canvasSize.x * 0.5f, canvasPos.y + canvasSize.y * 0.5f},
                            m_viewState.pan,
                            m_viewState.zoom};
    const ImGuiIO& io = ImGui::GetIO();
    const bool middleDragging = canvasActive && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f);
    handleSceneCanvasNavigation(io.MousePos, io.MouseWheel, io.MouseDelta, hovered, middleDragging,
                                m_viewState, canvas);

    ImDrawList& drawList = *ImGui::GetWindowDrawList();
    drawList.PushClipRect(canvas.canvasPos, canvas.canvasEnd, true);
    drawList.AddRectFilled(canvas.canvasPos, canvas.canvasEnd, IM_COL32(28, 31, 36, 255));
    drawSceneCanvasGrid(drawList, canvas);
    drawPreview(drawList, canvas, session);
    const CombatBox* editableBox = drawBoxes(drawList, canvas, session, document.data());
    handleCanvasDrag(session, registry, document, canvas, hovered, editableBox);
    drawList.PopClipRect();
    ImGui::EndChild();
}

void BoxEditor::handleCanvasDrag(const BoxEditorSessionService& session,
                                 DocumentRegistry& registry,
                                 BoxDocument& document,
                                 const SceneCanvasFrame& canvas,
                                 bool hovered,
                                 const CombatBox* editableBox)
{
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !m_drag.active() && editableBox)
    {
        if (const auto hit = hitTestFrontFace(canvas, *editableBox, mouse))
        {
            const ImVec2 world = sceneScreenToWorld(canvas, mouse);
            m_drag.begin(document, session.selectedTrack, session.selectedKey, world.x, world.y,
                         hit->positiveX, hit->negativeX, hit->positiveZ, hit->negativeZ);
        }
    }

    // 拖出画布后仍跟踪原来的关键帧，释放当帧的位置也要计入事务。
    if (!m_drag.active())
        return;
    if ((!ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseReleased(ImGuiMouseButton_Left)) ||
        canRouteGestureCancel() || !ImGui::IsMousePosValid())
    {
        m_drag.cancel(registry);
        return;
    }
    const ImVec2 world = sceneScreenToWorld(canvas, mouse);
    m_drag.update(registry, document, world.x, world.y);
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        m_drag.finish(registry, document);
}

void BoxEditor::drawInspector(EditorContext& context, BoxDocument& document)
{
    m_inspectorDrawn = true;
    m_inspector.draw(context, document);
}
}  // namespace editor
