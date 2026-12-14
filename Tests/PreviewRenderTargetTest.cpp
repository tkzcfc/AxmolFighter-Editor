#include "doctest/doctest.h"

#include "runtime/axmol/PreviewRenderTarget.h"

#include <type_traits>

namespace editor
{
static_assert(!std::is_copy_constructible_v<PreviewRenderTarget>);
static_assert(!std::is_copy_assignable_v<PreviewRenderTarget>);

TEST_CASE("Preview render size grows axes independently and reuses capacity")
{
    PreviewRenderSize size;
    REQUIRE(size.request(768, 256.25f));
    CHECK(size.requestedHeight == 257);
    CHECK(size.capacityWidth == 768);
    CHECK(size.capacityHeight == 512);
    CHECK_FALSE(size.request(768, 512));
    CHECK_FALSE(size.request(0, -1));
    CHECK(size.requestedWidth == 1);
    CHECK(size.requestedHeight == 1);
    REQUIRE(size.request(769, 1));
    CHECK(size.capacityWidth == 1280);
    CHECK(size.capacityHeight == 512);
    REQUIRE(size.request(2, 1537));
    CHECK(size.capacityWidth == 1280);
    CHECK(size.capacityHeight == 1792);
}

TEST_CASE("Preview render size preserves failed requests for retry and resets both dimensions")
{
    PreviewRenderSize size;
    REQUIRE(size.request(512, 320));
    size.clearCapacity();
    CHECK(size.requestedWidth == 512);
    CHECK(size.requestedHeight == 320);
    CHECK(size.capacityWidth == 0);
    CHECK(size.capacityHeight == 0);
    REQUIRE(size.request(512, 320));
    size.reset();
    CHECK(size.requestedWidth == 0);
    CHECK(size.requestedHeight == 0);
    CHECK(size.capacityWidth == 0);
    CHECK(size.capacityHeight == 0);
}

TEST_CASE("Empty Spine preview target can reset repeatedly without a renderer")
{
    PreviewRenderTarget target{PreviewRenderTarget::ReleasePolicy::CleanRendererFirst};
    target.reset();
    target.reset();
    CHECK(target.texture() == nullptr);
    CHECK(target.size().requestedWidth == 0);
    CHECK(target.size().capacityHeight == 0);
}
}  // namespace editor
