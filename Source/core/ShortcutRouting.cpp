#include "core/ShortcutRouting.h"

namespace editor
{
namespace
{
thread_local ShortcutRoutingFrame* activeRoutingFrame = nullptr;

bool popupOpen()
{
    return ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
}

bool keyboardAvailable()
{
    const ImGuiIO& io = ImGui::GetIO();
    // WantCaptureKeyboard also covers ordinary focused editor panels, where commands remain usable.
    return !io.AppFocusLost && !io.WantTextInput && !ShortcutRoutingFrame::captured() && !popupOpen();
}
}  // namespace

ShortcutRoutingFrame::ShortcutRoutingFrame()
    : m_context(ImGui::GetCurrentContext()), m_previous(activeRoutingFrame), m_shortcutsCaptured(popupOpen())
{
    // MenuItem may pop the open stack before the late shortcut query.
    activeRoutingFrame = this;
}

ShortcutRoutingFrame::~ShortcutRoutingFrame()
{
    activeRoutingFrame = m_previous;
}

ShortcutRoutingFrame* ShortcutRoutingFrame::current()
{
    auto* context = ImGui::GetCurrentContext();
    for (auto* frame = activeRoutingFrame; frame; frame = frame->m_previous)
        if (frame->m_context == context)
            return frame;
    return nullptr;
}

bool ShortcutRoutingFrame::captured()
{
    const auto* frame = current();
    return frame && frame->m_shortcutsCaptured;
}

void ShortcutRoutingFrame::capture()
{
    if (auto* frame = current())
        frame->m_shortcutsCaptured = true;
}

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
