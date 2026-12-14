#pragma once

#include "imgui.h"

namespace editor
{
// Scope one editor render pass, from before the first menu through late dispatch.
class ShortcutRoutingFrame final
{
public:
    ShortcutRoutingFrame();
    ~ShortcutRoutingFrame();

    ShortcutRoutingFrame(const ShortcutRoutingFrame&) = delete;
    ShortcutRoutingFrame& operator=(const ShortcutRoutingFrame&) = delete;

    static bool captured();
    static void capture();

private:
    static ShortcutRoutingFrame* current();

    ImGuiContext* m_context = nullptr;
    ShortcutRoutingFrame* m_previous = nullptr;
    bool m_shortcutsCaptured = false;
};

// Query during the current ImGui frame, after the relevant widgets have been submitted.
// Global commands query in onAfterImGuiRender, after all panels and tools establish ownership.
bool canRouteGlobalShortcut();

// Window focus is meaningful inside the panel's Begin/End scope, including docked children.
bool canRouteFocusedPanelShortcut(ImGuiFocusedFlags flags = ImGuiFocusedFlags_RootAndChildWindows);

// Only active gesture owners may query this; their own active item must not prevent cancellation.
bool canRouteGestureCancel();
}  // namespace editor
