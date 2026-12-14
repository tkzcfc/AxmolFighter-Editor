#pragma once

#include "2d/SpriteFrame.h"
#include "imgui.h"

#include <array>

namespace editor
{
struct AnimationFrameData;

// UV 和顶点都按源图左上、右上、右下、左下排列。
std::array<ImVec2, 4> atlasFrameUvs(ImVec2 origin, ImVec2 size, ImVec2 atlasSize, bool rotated, bool insetHalfTexel);
// Box 预览使用像素边界，帧动画预览遵循引擎的半纹素开关。
std::array<ImVec2, 4> spriteFrameUvs(ax::SpriteFrame* frame);
std::array<ImVec2, 4> animationFrameUvs(ax::SpriteFrame* frame);

ImVec2 transformFramePoint(const ImVec2& local, const AnimationFrameData& frame);
std::array<ImVec2, 4> frameWorldCorners(const AnimationFrameData& frame, float width, float height);
std::array<ImVec2, 4> frameWorldCorners(const AnimationFrameData& frame, const ax::Size& sourceSize);
}  // namespace editor
