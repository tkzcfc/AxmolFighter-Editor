#include "doctest/doctest.h"

#include "features/combat/domain/BoxTrackOperations.h"

namespace editor::box_track
{
TEST_CASE("Box track inserts return sorted indices and replace matching keys")
{
    BoxTrack track;
    CHECK(keyBefore(track, 0) == nullptr);
    CHECK(resolveBoxKeyAt(track, 0) == nullptr);

    const CombatBox box = defaultCombatBox();
    const CombatBox expected{{0, 0, 0}, {40, 10, 80}};
    CHECK(box == expected);
    CHECK(upsertKey(track, {20, box}) == 0);
    CHECK(upsertKey(track, {10, box}) == 0);
    CHECK(upsertKey(track, {40, box}) == 2);
    CHECK(upsertKey(track, {30, box}) == 2);
    CHECK(upsertKey(track, {20, std::nullopt}) == 1);
    const std::vector<BoxKey> keys{{10, box}, {20, std::nullopt}, {30, box}, {40, box}};
    CHECK(track.keys == keys);
}

TEST_CASE("Adding a box key inherits only the strict predecessor's box")
{
    BoxTrack track;
    const CombatBox custom{{1, 2, 3}, {4, 5, 6}};
    track.keys = {{10, custom}, {20, defaultCombatBox()}, {30, std::nullopt}};

    CHECK(upsertKeyAt(track, 20) == 1);
    REQUIRE(track.keys.size() == 3);
    CHECK(track.keys[1].box == custom);
    CHECK(upsertKeyAt(track, 15) == 1);
    CHECK(upsertKeyAt(track, 40) == 4);
    const std::vector<BoxKey> expected{{10, custom}, {15, custom}, {20, custom}, {30, std::nullopt}, {40, defaultCombatBox()}};
    CHECK(track.keys == expected);
}

TEST_CASE("Box track predecessor excludes the current key and respects clear keys")
{
    BoxTrack track;
    track.keys = {{10, defaultCombatBox()}, {20, std::nullopt}};
    CHECK(keyBefore(track, 10) == nullptr);
    CHECK(resolveBoxKeyAt(track, 10) == &track.keys[0]);
    CHECK(keyBefore(track, 15) == &track.keys[0]);
    CHECK(keyBefore(track, 20) == &track.keys[0]);
    CHECK(resolveBoxKeyAt(track, 20) == &track.keys[1]);
    CHECK(resolveBoxAt(track, 20) == nullptr);
    CHECK(keyBefore(track, 21) == &track.keys[1]);
}
}  // namespace editor::box_track
