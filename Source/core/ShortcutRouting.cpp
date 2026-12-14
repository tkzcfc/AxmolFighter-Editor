#include "core/ShortcutRouting.h"

namespace editor
{
namespace
{
bool keyboardAvailable()
{
    const ImGuiIO& io = ImGui::GetIO();
    // WantCaptureKeyboard also covers ordinary focused editor panels, where commands remain usable.
    return !io.AppFocusLost && !io.WantTextInput &&
           !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
}
}  // namespace

bool canRouteGlobalShortcut()
{
    return keyboardAvailable() && !ImGui::IsAnyItemActive();
}

bool canRouteFocusedPanelShortcut(ImGuiFocusedFlags flags)
{
    return canRouteGlobalShortcut() && ImGui::IsWindowFocused(flags);
}

bool canRouteGestureCancel()
{
    return keyboardAvailable() && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
}
}  // namespace editor
