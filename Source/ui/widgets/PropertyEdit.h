#pragma once

#include <string_view>

namespace editor
{
struct PropertyEditPhase
{
    bool changed = false;
    bool activated = false;
    bool active = false;
    bool deactivated = false;
    bool deactivatedAfterEdit = false;
};

struct PropertyEditDecision
{
    bool claim;
    bool commit;
    bool cancel;
};

// Scene and Layer snapshot before drawing. An inactive change can claim and commit in the same frame.
constexpr PropertyEditDecision decidePropertyEdit(std::string_view activeKey,
                                                  std::string_view key,
                                                  bool prepared,
                                                  PropertyEditPhase phase)
{
    const bool claim = activeKey.empty() && (phase.activated || phase.changed);
    const auto owner = claim ? key : activeKey;
    const bool commit = owner == key && (phase.deactivated || (phase.changed && !phase.active));
    const bool cancel = !commit && prepared && owner.empty();
    return {claim, commit, cancel};
}
}  // namespace editor
