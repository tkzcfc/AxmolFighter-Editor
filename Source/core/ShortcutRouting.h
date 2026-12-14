#pragma once

#include "imgui.h"

namespace editor
{
// Query during the current ImGui frame, after the relevant widgets have been submitted.
// Global commands query in onAfterImGuiRender, after all panels and tools establish ownership.
bool canRouteGlobalShortcut();

// Window focus is meaningful inside the panel's Begin/End scope, including docked children.
bool canRouteFocusedPanelShortcut(ImGuiFocusedFlags flags = ImGuiFocusedFlags_RootAndChildWindows);

// Only active gesture owners may query this; their own active item must not prevent cancellation.
bool canRouteGestureCancel();
}  // namespace editor
