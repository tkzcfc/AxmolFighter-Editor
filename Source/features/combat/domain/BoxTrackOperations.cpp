#include "features/combat/domain/BoxTrackOperations.h"

#include <algorithm>
#include <utility>

namespace editor::box_track
{
CombatBox defaultCombatBox()
{
    return {{0, 0, 0}, {40, 10, 80}};
}

std::size_t upsertKey(BoxTrack& track, BoxKey key)
{
    const auto it = std::ranges::lower_bound(track.keys, key.timeMs, {}, &BoxKey::timeMs);
    const auto index = static_cast<std::size_t>(it - track.keys.begin());
    if (it != track.keys.end() && it->timeMs == key.timeMs)
        *it = std::move(key);
    else
        track.keys.insert(it, std::move(key));
    return index;
}

std::size_t upsertKeyAt(BoxTrack& track, std::int32_t timeMs)
{
    const BoxKey* previous = keyBefore(track, timeMs);
    return upsertKey(track, {timeMs, previous && previous->box ? *previous->box : defaultCombatBox()});
}

const BoxKey* keyBefore(const BoxTrack& track, std::int32_t timeMs)
{
    const auto it = std::ranges::lower_bound(track.keys, timeMs, {}, &BoxKey::timeMs);
    return it == track.keys.begin() ? nullptr : &*(it - 1);
}
}  // namespace editor::box_track
