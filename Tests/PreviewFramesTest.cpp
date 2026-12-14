#include "runtime/axmol/PreviewFrames.h"
#include "doctest/doctest.h"

#include <utility>

namespace editor
{
TEST_CASE("Preview frames retain each occurrence across session moves and release on replacement")
{
    ax::RefPtr<ax::SpriteFrame> sprite(ax::ReferencedObject<ax::SpriteFrame>{new ax::SpriteFrame()});
    PreviewFrames frames;
    frames.push_back({sprite.get(), {}});
    frames.push_back({sprite.get(), {}});
    CHECK(sprite->getReferenceCount() == 3u);

    PreviewFrames saved = std::move(frames);
    CHECK(sprite->getReferenceCount() == 3u);
    {
        PreviewFrames pending;
        pending.push_back({sprite.get(), {}});
        CHECK(sprite->getReferenceCount() == 4u);
    }
    CHECK(sprite->getReferenceCount() == 3u);
    saved = PreviewFrames{};
    CHECK(sprite->getReferenceCount() == 1u);
}

TEST_CASE("Preview frame playback clamps delays without changing source data")
{
    PreviewFrame frame;
    frame.data.delayMs = -5;
    CHECK(frame.delayMs() == 1);
    CHECK(frame.data.delayMs == -5);
    frame.data.delayMs = 0;
    CHECK(frame.delayMs() == 1);
    frame.data.delayMs = 42;
    CHECK(frame.delayMs() == 42);
}
}  // namespace editor
