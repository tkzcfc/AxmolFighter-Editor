#include "scene/SceneContentEditor.h"

#include "core/EditorContext.h"
#include "core/EditorPreferencesService.h"
#include "core/ShortcutRouting.h"
#include "2d/RenderTexture.h"
#include "2d/Sprite.h"
#include "ImGui/ImGuiPresenter.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "renderer/Texture2D.h"
#include "scene/SceneNodeClipboardService.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>

#ifndef AXMOL_FIGHTER_EDITOR_LAYER_PREVIEW_RENDER_TEXTURE
#    define AXMOL_FIGHTER_EDITOR_LAYER_PREVIEW_RENDER_TEXTURE 1
#endif

namespace editor
{
namespace
{
constexpr const char* kIconMousePointer = "\xef\x89\x85";  // fa-mouse-pointer
constexpr const char* kIconHandPaper = "\xef\x89\x96";     // fa-hand-paper
constexpr const char* kPanToolId = "canvas.pan";
constexpr float kSceneLeftToolbarWidth = 44.0f;
constexpr float kAlignmentToolbarButtonWidth = 34.0f;
constexpr float kAlignmentToolbarButtonHeight = 28.0f;
constexpr const char* kIconAlignLeft = "\xef\x80\xb6";     // fa-align-left
constexpr const char* kIconAlignCenter = "\xef\x80\xb7";   // fa-align-center
constexpr const char* kIconAlignRight = "\xef\x80\xb8";    // fa-align-right
constexpr const char* kIconArrowUp = "\xef\x81\xa2";       // fa-arrow-up
constexpr const char* kIconArrowsAltV = "\xef\x8c\xb8";    // fa-arrows-alt-v
constexpr const char* kIconArrowDown = "\xef\x81\xa3";     // fa-arrow-down

int countVisibleNodes(const SceneNode& node)
{
    if (!node.visible)
        return 0;

    int total = 1;
    for (const SceneNode& child : node.children)
        total += countVisibleNodes(child);
    return total;
}

ImFont* iconFontForGlyph(unsigned int glyph)
{
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    if (!atlas || atlas->Fonts.Size == 0)
        return nullptr;

    for (ImFont* font : atlas->Fonts)
    {
        if (font && font->IsGlyphInFont(static_cast<ImWchar>(glyph)) &&
            (font->IsGlyphInFont(0xf07b) || font->IsGlyphInFont(0xf06e)))
            return font;
    }
    return nullptr;
}

ImVec2 worldToScreen(const SceneCanvasFrame& frame, const ImVec2& world)
{
    return sceneWorldToScreen(frame, world);
}

ImVec2 screenToWorld(const SceneCanvasFrame& frame, const ImVec2& screen)
{
    return sceneScreenToWorld(frame, screen);
}

void drawCanvasGrid(ImDrawList* drawList, const SceneCanvasFrame& frame)
{
    if (drawList)
        drawSceneCanvasGrid(*drawList, frame);
}

struct RootBoundsAffine
{
    float a = 1.0f;
    float b = 0.0f;
    float c = 0.0f;
    float d = 1.0f;
    float tx = 0.0f;
    float ty = 0.0f;
};

RootBoundsAffine multiplyAffine(const RootBoundsAffine& lhs, const RootBoundsAffine& rhs)
{
    return {lhs.a * rhs.a + lhs.c * rhs.b,
            lhs.b * rhs.a + lhs.d * rhs.b,
            lhs.a * rhs.c + lhs.c * rhs.d,
            lhs.b * rhs.c + lhs.d * rhs.d,
            lhs.a * rhs.tx + lhs.c * rhs.ty + lhs.tx,
            lhs.b * rhs.tx + lhs.d * rhs.ty + lhs.ty};
}

ImVec2 transformPoint(const RootBoundsAffine& transform, const ImVec2& point)
{
    return ImVec2(transform.a * point.x + transform.c * point.y + transform.tx,
                  transform.b * point.x + transform.d * point.y + transform.ty);
}

RootBoundsAffine rootBoundsTransform(const SceneNode& root)
{
    const float width = std::max(1.0f, root.size.width);
    const float height = std::max(1.0f, root.size.height);
    const float radians = -root.rotation * 3.14159265358979323846f / 180.0f;
    const float cosValue = std::cos(radians);
    const float sinValue = std::sin(radians);

    RootBoundsAffine translateToAnchor;
    translateToAnchor.tx = -root.anchor.x * width;
    translateToAnchor.ty = -root.anchor.y * height;

    RootBoundsAffine scale;
    scale.a = root.scale.x;
    scale.d = root.scale.y;

    RootBoundsAffine rotate;
    rotate.a = cosValue;
    rotate.b = sinValue;
    rotate.c = -sinValue;
    rotate.d = cosValue;

    RootBoundsAffine translateToPosition;
    translateToPosition.tx = root.position.x;
    translateToPosition.ty = root.position.y;

    return multiplyAffine(translateToPosition, multiplyAffine(rotate, multiplyAffine(scale, translateToAnchor)));
}

ImU32 sceneColorToU32(const SceneColor& color, float alphaScale = 1.0f)
{
    const auto component = [](float value) {
        return static_cast<int>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return IM_COL32(component(color.r),
                    component(color.g),
                    component(color.b),
                    component(std::clamp(color.a * alphaScale, 0.0f, 1.0f)));
}

void drawRootBounds(ImDrawList& drawList, const SceneNode& root, const SceneCanvasFrame& frame, const SceneColor& color)
{
    const float width = std::max(1.0f, root.size.width);
    const float height = std::max(1.0f, root.size.height);
    const RootBoundsAffine transform = rootBoundsTransform(root);
    const std::array<ImVec2, 4> worldCorners = {transformPoint(transform, ImVec2(0.0f, 0.0f)),
                                                transformPoint(transform, ImVec2(width, 0.0f)),
                                                transformPoint(transform, ImVec2(width, height)),
                                                transformPoint(transform, ImVec2(0.0f, height))};

    ImVec2 screenCorners[4] = {};
    for (int index = 0; index < 4; ++index)
        screenCorners[index] = worldToScreen(frame, worldCorners[index]);

    drawList.AddConvexPolyFilled(screenCorners, 4, sceneColorToU32(color, 0.09f));
    drawList.AddPolyline(screenCorners, 4, sceneColorToU32(color), ImDrawFlags_Closed, 1.5f);

    for (const ImVec2& point : screenCorners)
        drawList.AddCircleFilled(point, 3.0f, sceneColorToU32(color, 1.1f), 10);
}

SceneVec2 selectedKeyboardMoveDelta()
{
    SceneVec2 delta;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
        delta.x -= 1.0f;
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
        delta.x += 1.0f;
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        delta.y += 1.0f;
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        delta.y -= 1.0f;
    return delta;
}

bool isKeyboardMoveKeyDown()
{
    return ImGui::IsKeyDown(ImGuiKey_LeftArrow) || ImGui::IsKeyDown(ImGuiKey_RightArrow) ||
           ImGui::IsKeyDown(ImGuiKey_UpArrow) || ImGui::IsKeyDown(ImGuiKey_DownArrow);
}

bool moveSelectedNode(SceneDocument& document, const SceneVec2& delta)
{
    if (delta.x == 0.0f && delta.y == 0.0f)
        return false;

    SceneNode* node = document.selectedNode();
    if (!node || node->id == "root" || node->locked)
        return false;

    node->position.x += delta.x;
    node->position.y += delta.y;
    document.markDirty();
    return true;
}

bool ownsKeyboardMoveTransaction(const SceneDocument& document, const SceneContentSessionState& session)
{
    return session.keyboardMoveTransactionActive && document.ownsUndoTransaction(session.keyboardMoveTransactionGeneration);
}
}  // namespace

SceneContentSessionState& SceneContentSessionStore::forDocument(DocumentId id)
{
    auto& session = m_sessions[id.value];
    if (!session)
        session = std::make_unique<SceneContentSessionState>();
    return *session;
}

bool SceneContentSessionStore::contains(DocumentId id) const
{
    return m_sessions.contains(id.value);
}

void SceneContentSessionStore::erase(DocumentId id)
{
    m_sessions.erase(id.value);
}

std::vector<DocumentId> SceneContentSessionStore::documentIds() const
{
    std::vector<DocumentId> ids;
    ids.reserve(m_sessions.size());
    for (const auto& [id, session] : m_sessions)
    {
        (void)session;
        ids.push_back(DocumentId{id});
    }
    return ids;
}

void SceneContentEditor::deactivate(DocumentId documentId,
                                    SceneDocument& document,
                                    const SceneContentExtensionHooks& extensionHooks)
{
    if (!m_sessions.contains(documentId))
        return;

    SceneContentSessionState& session = m_sessions.forDocument(documentId);
    commitKeyboardMoveTransaction(document, session);
    session.nodeSelectTool.cancel(document);
    if (extensionHooks.cancelActiveInteraction)
        extensionHooks.cancelActiveInteraction(document);
    session.inspector.finishEdit(document);
    session.leftPan = session.middlePan = false;
    session.blockHeldKeys = true;
    session.blockHeldCanvasGesture = true;
    session.canvasGestureTransactionGeneration = 0;
}

void SceneContentEditor::onDocumentClosed(DocumentId documentId)
{
    // Destroying the session releases its preview tree and render texture even after the owner is gone.
    m_sessions.erase(documentId);
}

std::vector<DocumentId> SceneContentEditor::documentIds() const
{
    return m_sessions.documentIds();
}

bool consumeSceneDeletePress()
{
    if (!ImGui::IsKeyPressed(ImGuiKey_Delete, false))
        return false;
    // Focus can move to another scene panel before this frame finishes.
    ImGui::SetKeyOwner(ImGuiKey_Delete, ImGui::GetID("##SceneDelete"), ImGuiInputFlags_LockThisFrame);
    return true;
}

SceneCanvasContext SceneContentEditor::handleCanvasInput(EditorContext& context,
                                                        SceneDocument& document,
                                                        DocumentId documentId,
                                                        SceneCanvasFrame& frame,
                                                        const SceneContentExtensionHooks& extensionHooks)
{
    auto& session = sessionFor(documentId);
    ImGui::PushID(std::to_string(documentId.value).c_str());
    ImGui::InvisibleButton("##SceneCanvas", frame.canvasSize,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    ImGui::PopID();
    const bool hovered = ImGui::IsItemHovered();
    const ImGuiIO& io = ImGui::GetIO();
    const bool captured = ImGui::IsItemActive() && !io.AppFocusLost && !io.WantTextInput &&
                          !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) &&
                          ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    const bool leftMouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    const bool canvasOwnsInput = captured || (!leftMouseDown && !ImGui::IsMouseDown(ImGuiMouseButton_Middle) &&
                                              canRouteFocusedPanelShortcut());
    const bool gestureInvalidated = session.canvasGestureTransactionGeneration != 0 &&
                                    !document.ownsUndoTransaction(session.canvasGestureTransactionGeneration);
    if (!canvasOwnsInput || gestureInvalidated)
    {
        session.nodeSelectTool.cancel(document);
        if (extensionHooks.cancelActiveInteraction)
            extensionHooks.cancelActiveInteraction(document);
        session.canvasGestureTransactionGeneration = 0;
        session.blockHeldCanvasGesture = true;
        session.leftPan = session.middlePan = false;
    }
    if (!leftMouseDown || (canvasOwnsInput && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !gestureInvalidated))
        session.blockHeldCanvasGesture = false;
    const bool canvasInteractionAllowed = canvasOwnsInput && !session.blockHeldCanvasGesture;
    SceneCanvasViewState viewState{session.zoom, session.pan};
    const bool panToolActive = session.activeToolId == kPanToolId;
    const bool unmodifiedInput = !io.KeyCtrl && !io.KeyShift && !io.KeyAlt && !io.KeySuper;
    const bool navigationStartAllowed = canvasOwnsInput && unmodifiedInput && hovered && !gestureInvalidated;
    const bool temporaryPanActive = navigationStartAllowed && ImGui::IsKeyDown(ImGuiKey_Space);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        session.leftPan = navigationStartAllowed && (panToolActive || temporaryPanActive);
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        session.leftPan = false;
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
        session.middlePan = navigationStartAllowed;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle))
        session.middlePan = false;
    // A pan belongs to its original press until release, even outside the canvas rectangle.
    const bool panning = (session.leftPan && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) ||
                         (session.middlePan && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f));
    const bool wheelAllowed = hovered && canRouteGlobalShortcut() && !gestureInvalidated &&
                              !document.hasActiveUndoTransaction() && !session.leftPan && !session.middlePan;
    handleSceneCanvasNavigation(io.MousePos,
                                wheelAllowed ? io.MouseWheel : 0.0f,
                                io.MouseDelta,
                                wheelAllowed || panning,
                                panning,
                                viewState,
                                frame);
    session.zoom = viewState.zoom;
    session.pan = viewState.pan;

    SceneCanvasContext canvasContext{frame.canvasPos,
                                     frame.canvasEnd,
                                     frame.canvasSize,
                                     hovered && !temporaryPanActive && !session.leftPan && !session.middlePan &&
                                         canvasInteractionAllowed,
                                     session.zoom,
                                     std::string_view(session.activeToolId),
                                     ImGui::GetWindowDrawList(),
                                     [frame](const ImVec2& world) {
                                         return worldToScreen(frame, world);
                                     },
                                     [frame](const ImVec2& screen) {
                                         return screenToWorld(frame, screen);
                                     }};

    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        session.nodeSelectTool.cancel(document);
        if (extensionHooks.cancelActiveInteraction)
            extensionHooks.cancelActiveInteraction(document);
    }
    handleKeyboardInput(context, document, documentId, extensionHooks);

    if (!canvasInteractionAllowed)
    {
        session.nodeSelectTool.reset();
    }
    else if (session.activeToolId == NodeSelectCanvasTool::kId)
    {
        session.nodeSelectTool.handleInput(context, document, canvasContext);
    }
    else if (panToolActive)
    {
        session.nodeSelectTool.reset();
    }
    else
    {
        session.nodeSelectTool.reset();
        if (document.canEditScene() && extensionHooks.handleCanvasInteraction)
            extensionHooks.handleCanvasInteraction(context, document, canvasContext);
    }
    session.canvasGestureTransactionGeneration =
        canvasInteractionAllowed && leftMouseDown && document.hasActiveUndoTransaction() ? document.transactionGeneration() : 0;

    return canvasContext;
}

void SceneContentEditor::draw(EditorContext& context,
                              SceneDocument& document,
                              DocumentId documentId,
                              std::uint64_t previewRevision,
                              const std::string& displayName,
                              const SceneContentExtensionHooks& extensionHooks)
{
    SceneContentSessionState& session = m_sessions.forDocument(documentId);

    const SceneNode* selected = document.selectedNode();
    ImGui::Text("Scene: %s", displayName.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("Nodes: %d  Visible: %d  Zoom: %.0f%%  Selected: %s",
                        document.nodeCount(),
                        countVisibleNodes(document.root()),
                        session.zoom * 100.0f,
                        selected ? selected->name.c_str() : "None");
    ImGui::SameLine();
    if (ImGui::SmallButton("Reset View"))
    {
        session.zoom = 1.0f;
        session.pan = {};
    }
    ImGui::Separator();

    const ImVec2 availableSize = ImGui::GetContentRegionAvail();
    const float contentHeight = std::max(availableSize.y, 240.0f);
    const float toolbarSpacing = ImGui::GetStyle().ItemSpacing.x;
    ImVec2 canvasSize(availableSize.x - kSceneLeftToolbarWidth - toolbarSpacing, contentHeight);
    canvasSize.x = std::max(canvasSize.x, 240.0f);

    drawLeftToolbar(context, document, session, extensionHooks, contentHeight);
    ImGui::SameLine();

    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    const ImVec2 canvasEnd(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y);
    const ImVec2 baseCenter(canvasPos.x + canvasSize.x * 0.5f, canvasPos.y + canvasSize.y * 0.5f);
    SceneCanvasFrame frame{canvasPos, canvasEnd, canvasSize, baseCenter, session.pan, session.zoom};

    const SceneCanvasContext canvasContext = handleCanvasInput(context, document, documentId, frame, extensionHooks);
    const bool hovered = ImGui::IsItemHovered();
    const ImGuiIO& io = ImGui::GetIO();

    session.previewRuntime.sync(document.root(), documentId, previewRevision, frame, session.pan, session.zoom);
#if AXMOL_FIGHTER_EDITOR_LAYER_PREVIEW_RENDER_TEXTURE
    session.previewRuntime.renderToTexture(frame);
#endif

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->PushClipRect(canvasPos, canvasEnd, true);
    drawList->AddRectFilled(canvasPos, canvasEnd, IM_COL32(28, 31, 36, 255));
    drawList->AddRect(canvasPos, canvasEnd, IM_COL32(72, 78, 86, 255));

    drawCanvasGrid(drawList, frame);
#if AXMOL_FIGHTER_EDITOR_LAYER_PREVIEW_RENDER_TEXTURE
    if (session.previewRuntime.renderTexture() && session.previewRuntime.renderTexture()->getSprite())
    {
        ax::Sprite* renderTextureSprite = session.previewRuntime.renderTexture()->getSprite();
        const float uMax =
            session.previewRuntime.renderTextureCapacityWidth() > 0
                ? std::clamp(static_cast<float>(session.previewRuntime.renderTextureRequestedWidth()) /
                                 static_cast<float>(session.previewRuntime.renderTextureCapacityWidth()),
                             0.0f,
                             1.0f)
                : 1.0f;
        const float vMax =
            session.previewRuntime.renderTextureCapacityHeight() > 0
                ? std::clamp(static_cast<float>(session.previewRuntime.renderTextureRequestedHeight()) /
                                 static_cast<float>(session.previewRuntime.renderTextureCapacityHeight()),
                             0.0f,
                             1.0f)
                : 1.0f;
        const ImVec2 uv0(0.0f, renderTextureSprite->isFlippedY() ? vMax : 0.0f);
        const ImVec2 uv1(uMax, renderTextureSprite->isFlippedY() ? 0.0f : vMax);
        ImGui::SetCursorScreenPos(canvasPos);
        ax::extension::ImGuiPresenter::getInstance()->image(renderTextureSprite->getTexture(), canvasSize, uv0, uv1);
    }
#else
    if (session.previewRuntime.rootNode())
    {
        ImGui::SetCursorScreenPos(canvasPos);
        ax::extension::ImGuiPresenter::getInstance()->node(session.previewRuntime.rootNode());
    }
#endif

    bool showRootBounds = true;
    SceneColor rootBoundsColor = {104.0f / 255.0f, 180.0f / 255.0f, 1.0f, 210.0f / 255.0f};
    if (auto preferences = context.services().get<EditorPreferencesService>())
    {
        showRootBounds = preferences->showRootBounds();
        rootBoundsColor = preferences->rootBoundsColor();
    }
    if (showRootBounds)
        drawRootBounds(*drawList, document.root(), frame, rootBoundsColor);

    if (extensionHooks.drawCanvasOverlay)
        extensionHooks.drawCanvasOverlay(context, document, canvasContext);
    if (session.activeToolId == NodeSelectCanvasTool::kId)
        session.nodeSelectTool.drawOverlay(context, document, canvasContext);

    if (hovered)
    {
        const ImVec2 mouseWorld = screenToWorld(frame, io.MousePos);
        char label[96] = {};
        std::snprintf(label, sizeof(label), "X %.1f  Y %.1f", mouseWorld.x, mouseWorld.y);
        const ImVec2 labelSize = ImGui::CalcTextSize(label);
        const ImVec2 labelMin(canvasEnd.x - labelSize.x - 12.0f, canvasEnd.y - labelSize.y - 10.0f);
        const ImVec2 labelMax(canvasEnd.x - 6.0f, canvasEnd.y - 5.0f);
        drawList->AddRectFilled(labelMin, labelMax, IM_COL32(18, 21, 25, 220), 3.0f);
        drawList->AddText(ImVec2(labelMin.x + 5.0f, labelMin.y + 3.0f), IM_COL32(214, 222, 230, 255), label);
    }

    drawList->PopClipRect();
}

void SceneContentEditor::drawLeftToolbar(EditorContext& context,
                                         SceneDocument& document,
                                         SceneContentSessionState& session,
                                         const SceneContentExtensionHooks& extensionHooks,
                                         float height)
{
    const std::string previousToolId = session.activeToolId;
    SceneCanvasToolbarContext toolbar(session.activeToolId);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(18, 21, 25, 230));
    ImGui::BeginChild("SceneLeftToolbar", ImVec2(kSceneLeftToolbarWidth, height), true);

    toolbar.drawToolButton(NodeSelectCanvasTool::kId,
                           "Node Edit",
                           kIconMousePointer,
                           0xf245,
                           "Edit and drag nodes on the content canvas",
                           "N");
    toolbar.drawToolButton(kPanToolId,
                           "Pan",
                           kIconHandPaper,
                           0xf256,
                           "Drag the canvas with the left mouse button",
                           "P");

    if (extensionHooks.drawToolbar)
        extensionHooks.drawToolbar(context, document, toolbar);

    ImGui::Separator();
    drawAlignmentToolbar(document, session);

    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    if (session.activeToolId != previousToolId)
    {
        commitKeyboardMoveTransaction(document, session);
        session.blockHeldKeys = true;
        session.blockHeldCanvasGesture = true;
        session.nodeSelectTool.cancel(document);
        if (extensionHooks.cancelActiveInteraction)
            extensionHooks.cancelActiveInteraction(document);
    }
}

void SceneContentEditor::drawAlignmentToolbar(SceneDocument& document, SceneContentSessionState& session)
{
    const bool enabled = !document.hasActiveUndoTransaction() && document.canAlignSelectedNodeToParent();

    struct Tool
    {
        const char* label;
        const char* icon;
        unsigned int iconGlyph;
        const char* tooltip;
        SceneNodeParentAlignment alignment;
    };

    constexpr Tool tools[] = {
        {"L", kIconAlignLeft, 0xf036, "Align left", SceneNodeParentAlignment::Left},
        {"HC", kIconAlignCenter, 0xf037, "Align horizontal center", SceneNodeParentAlignment::HorizontalCenter},
        {"R", kIconAlignRight, 0xf038, "Align right", SceneNodeParentAlignment::Right},
        {"T", kIconArrowUp, 0xf062, "Align top", SceneNodeParentAlignment::Top},
        {"VC", kIconArrowsAltV, 0xf338, "Align vertical center", SceneNodeParentAlignment::VerticalCenter},
        {"B", kIconArrowDown, 0xf063, "Align bottom", SceneNodeParentAlignment::Bottom},
    };

    ImGui::PushID("AlignmentToolbar");
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(43, 48, 55, 245));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(64, 74, 86, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(76, 137, 210, 255));

    for (int index = 0; index < static_cast<int>(std::size(tools)); ++index)
    {
        const Tool& tool = tools[index];
        const float availableWidth = ImGui::GetContentRegionAvail().x;
        if (availableWidth > kAlignmentToolbarButtonWidth)
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (availableWidth - kAlignmentToolbarButtonWidth) * 0.5f);

        if (!enabled)
            ImGui::BeginDisabled();

        ImFont* iconFont = iconFontForGlyph(tool.iconGlyph);
        const char* visibleLabel = iconFont ? tool.icon : tool.label;
        if (iconFont)
            ImGui::PushFont(iconFont, 0.0f);
        const bool clicked = ImGui::Button(visibleLabel, ImVec2(kAlignmentToolbarButtonWidth, kAlignmentToolbarButtonHeight));
        if (iconFont)
            ImGui::PopFont();

        if (clicked)
        {
            if (document.alignSelectedNodeToParent(tool.alignment))
                session.nodeSelectTool.reset();
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", tool.tooltip);

        if (!enabled)
            ImGui::EndDisabled();
    }

    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    ImGui::PopID();
}

void SceneContentEditor::handleKeyboardInput(EditorContext& context,
                                             SceneDocument& document,
                                             DocumentId documentId,
                                             const SceneContentExtensionHooks& extensionHooks)
{
    auto& session = sessionFor(documentId);
    const bool keyboardFocused = canRouteFocusedPanelShortcut();
    const bool held = isKeyboardMoveKeyDown();
    if (session.keyboardMoveTransactionActive &&
        (!ownsKeyboardMoveTransaction(document, session) || !held || !keyboardFocused || ImGui::IsMouseClicked(ImGuiMouseButton_Left)))
        commitKeyboardMoveTransaction(document, session);
    if (!held)
        session.blockHeldKeys = false;
    else if (!keyboardFocused || ImGui::IsMouseDown(ImGuiMouseButton_Left))
        session.blockHeldKeys = true;

    const bool blockedByOtherTransaction = document.hasActiveUndoTransaction() && !session.keyboardMoveTransactionActive;
    if (blockedByOtherTransaction && held)
        session.blockHeldKeys = true;
    if (keyboardFocused && !blockedByOtherTransaction && document.canEditScene())
    {
        if (!document.hasActiveUndoTransaction() && consumeSceneDeletePress())
        {
            bool handled = false;
            if (session.activeToolId != NodeSelectCanvasTool::kId && extensionHooks.deleteSelection)
                handled = extensionHooks.deleteSelection(document);
            if (!handled && session.activeToolId == NodeSelectCanvasTool::kId)
                document.deleteNode(document.selectedNodeId());
            session.nodeSelectTool.reset();
            session.blockHeldKeys = held;
            return;
        }
        handleNodeClipboardShortcuts(context, document, documentId, session);

        const SceneVec2 delta = session.blockHeldKeys || ImGui::IsMouseDown(ImGuiMouseButton_Left) ? SceneVec2{} : selectedKeyboardMoveDelta();
        if (delta.x != 0.0f || delta.y != 0.0f)
        {
            bool startedTransaction = false;
            if (!session.keyboardMoveTransactionActive)
            {
                session.keyboardMoveTransactionActive = document.beginUndoTransaction();
                startedTransaction = session.keyboardMoveTransactionActive;
                if (startedTransaction)
                    session.keyboardMoveTransactionGeneration = document.transactionGeneration();
            }

            bool handled = false;
            if (ownsKeyboardMoveTransaction(document, session))
            {
                if (extensionHooks.moveSelection)
                    handled = extensionHooks.moveSelection(document, delta);
                if (!handled && ownsKeyboardMoveTransaction(document, session))
                    handled = moveSelectedNode(document, delta);
            }

            if (handled)
                session.nodeSelectTool.reset();
            else if (startedTransaction && ownsKeyboardMoveTransaction(document, session))
            {
                document.cancelUndoTransaction();
                session.keyboardMoveTransactionActive = false;
                session.keyboardMoveTransactionGeneration = 0;
            }
        }
    }
}

void SceneContentEditor::commitKeyboardMoveTransaction(SceneDocument& document, SceneContentSessionState& session)
{
    if (!session.keyboardMoveTransactionActive)
        return;

    if (ownsKeyboardMoveTransaction(document, session))
        document.commitUndoTransaction();
    session.blockHeldKeys = true;
    session.keyboardMoveTransactionActive = false;
    session.keyboardMoveTransactionGeneration = 0;
}

void SceneContentEditor::handleNodeClipboardShortcuts(EditorContext& context,
                                                      SceneDocument& document,
                                                      DocumentId documentId,
                                                      SceneContentSessionState& session)
{
    ImGuiIO& io = ImGui::GetIO();
    if (!io.KeyCtrl)
        return;

    auto clipboard = context.services().get<SceneNodeClipboardService>();
    if (!clipboard)
        return;

    if (ImGui::IsKeyPressed(ImGuiKey_C, false))
    {
        clipboard->copySelectedNode(document, documentId);
        return;
    }

    if (!clipboard->hasNode() || !ImGui::IsKeyPressed(ImGuiKey_V, false))
        return;

    if (session.keyboardMoveTransactionActive)
        commitKeyboardMoveTransaction(document, session);
    if (document.hasActiveUndoTransaction())
        return;

    if (clipboard->pasteNode(document, documentId))
        session.nodeSelectTool.reset();
}
}  // namespace editor
