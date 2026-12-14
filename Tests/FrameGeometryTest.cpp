#include "doctest/doctest.h"

#include "animation/AnimationTypes.h"
#include "animation/FrameGeometry.h"

namespace editor
{
namespace
{
void checkPoint(ImVec2 actual, float x, float y)
{
    CHECK(actual.x == doctest::Approx(x).epsilon(0.00001));
    CHECK(actual.y == doctest::Approx(y).epsilon(0.00001));
}
}  // namespace

TEST_CASE("Frame UVs pair atlas pixels with source corners in drawing order")
{
    const ImVec2 origin(8, 4), size(16, 8), atlas(64, 32);
    const auto plain = atlasFrameUvs(origin, size, atlas, false, false);
    checkPoint(plain[0], 0.125f, 0.125f);
    checkPoint(plain[1], 0.375f, 0.125f);
    checkPoint(plain[2], 0.375f, 0.375f);
    checkPoint(plain[3], 0.125f, 0.375f);

    const auto rotated = atlasFrameUvs(origin, size, atlas, true, false);
    checkPoint(rotated[0], 0.25f, 0.125f);
    checkPoint(rotated[1], 0.25f, 0.625f);
    checkPoint(rotated[2], 0.125f, 0.625f);
    checkPoint(rotated[3], 0.125f, 0.125f);

    const auto inset = atlasFrameUvs(origin, size, atlas, true, true);
    checkPoint(inset[0], 15.5f / 64, 4.5f / 32);
    checkPoint(inset[1], 15.5f / 64, 19.5f / 32);
    checkPoint(inset[2], 8.5f / 64, 19.5f / 32);
    checkPoint(inset[3], 8.5f / 64, 4.5f / 32);
}

TEST_CASE("Frame corners use a Cartesian anchor and scale before counterclockwise rotation")
{
    AnimationFrameData frame;
    frame.anchor = {0.25f, 0.75f};
    frame.scale = {-2, 3};
    frame.rotation = 90;
    frame.offset = {10, 20};
    const auto corners = frameWorldCorners(frame, 8, 4);
    checkPoint(corners[0], 7, 24);
    checkPoint(corners[1], 7, 8);
    checkPoint(corners[2], 19, 8);
    checkPoint(corners[3], 19, 24);
}
}  // namespace editor
