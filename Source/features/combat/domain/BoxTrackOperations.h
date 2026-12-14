#pragma once

#include "features/combat/domain/CombatBoxTypes.h"

#include <cstddef>
#include <cstdint>

namespace editor::box_track
{
CombatBox defaultCombatBox();
std::size_t upsertKey(BoxTrack& track, BoxKey key);
std::size_t upsertKeyAt(BoxTrack& track, std::int32_t timeMs);

// Unlike resolveBoxKeyAt, exclude a key at timeMs even when it clears the box.
const BoxKey* keyBefore(const BoxTrack& track, std::int32_t timeMs);
}  // namespace editor::box_track
