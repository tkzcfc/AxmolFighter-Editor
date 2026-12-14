#include "animation/FrameGeometry.h"

#include "animation/AnimationTypes.h"
#include "renderer/Texture2D.h"

#include <cmath>
#include <utility>

namespace editor
{
std::array<ImVec2, 4> atlasFrameUvs(ImVec2 origin, ImVec2 size, ImVec2 atlasSize, bool rotated, bool insetHalfTexel)
{
    if (rotated)
        std::swap(size.x, size.y);
    float left, right, top, bottom;
    if (insetHalfTexel)
    {
        left   = (2.0f * origin.x + 1.0f) / (2.0f * atlasSize.x);
        right  = left + (size.x * 2.0f - 2.0f) / (2.0f * atlasSize.x);
        top    = (2.0f * origin.y + 1.0f) / (2.0f * atlasSize.y);
        bottom = top + (size.y * 2.0f - 2.0f) / (2.0f * atlasSize.y);
    }
    else
    {
        left   = origin.x / atlasSize.x;
        right  = (origin.x + size.x) / atlasSize.x;
        top    = origin.y / atlasSize.y;
        bottom = (origin.y + size.y) / atlasSize.y;
    }
    if (rotated)
        return {ImVec2(right, top), ImVec2(right, bottom), ImVec2(left, bottom), ImVec2(left, top)};
    return {ImVec2(left, top), ImVec2(right, top), ImVec2(right, bottom), ImVec2(left, bottom)};
}

namespace
{
std::array<ImVec2, 4> readFrameUvs(ax::SpriteFrame* frame, bool insetHalfTexel)
{
    if (!frame || !frame->getTexture())
        return {};
    const ax::Rect rect = frame->getRectInPixels();
    const float width   = static_cast<float>(frame->getTexture()->getPixelsWide());
    const float height  = static_cast<float>(frame->getTexture()->getPixelsHigh());
    return atlasFrameUvs({rect.origin.x, rect.origin.y}, {rect.size.width, rect.size.height}, {width, height},
                         frame->isRotated(), insetHalfTexel);
}
}  // namespace

std::array<ImVec2, 4> spriteFrameUvs(ax::SpriteFrame* frame)
{
    return readFrameUvs(frame, false);
}

std::array<ImVec2, 4> animationFrameUvs(ax::SpriteFrame* frame)
{
#if AX_FIX_ARTIFACTS_BY_STRECHING_TEXEL
    return readFrameUvs(frame, true);
#else
    return spriteFrameUvs(frame);
#endif
}

ImVec2 transformFramePoint(const ImVec2& local, const AnimationFrameData& frame)
{
    const float radians = frame.rotation * 3.14159265358979323846f / 180.0f;
    const float cosine  = std::cos(radians);
    const float sine    = std::sin(radians);
    const float x       = local.x * frame.scale.x;
    const float y       = local.y * frame.scale.y;
    return {frame.offset.x + x * cosine - y * sine, frame.offset.y + x * sine + y * cosine};
}

std::array<ImVec2, 4> frameWorldCorners(const AnimationFrameData& frame, float width, float height)
{
    const float left   = -frame.anchor.x * width;
    const float right  = (1.0f - frame.anchor.x) * width;
    const float bottom = -frame.anchor.y * height;
    const float top    = (1.0f - frame.anchor.y) * height;
    return {transformFramePoint({left, top}, frame), transformFramePoint({right, top}, frame),
            transformFramePoint({right, bottom}, frame), transformFramePoint({left, bottom}, frame)};
}

std::array<ImVec2, 4> frameWorldCorners(const AnimationFrameData& frame, const ax::Size& sourceSize)
{
    return frameWorldCorners(frame, sourceSize.width, sourceSize.height);
}
}  // namespace editor
