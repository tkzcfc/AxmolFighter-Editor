#pragma once

#include "2d/SpriteFrame.h"
#include "animation/AnimationTypes.h"
#include "base/RefPtr.h"

#include <algorithm>
#include <string>
#include <vector>

namespace editor
{
struct PreviewFrame
{
    ax::RefPtr<ax::SpriteFrame> spriteFrame;
    AnimationFrameData data;

    int delayMs() const { return std::max(1, data.delayMs); }
};

using PreviewFrames = std::vector<PreviewFrame>;

// Callers resolve paths and report errors. Store the borrowed result in PreviewFrame to keep it across ticks.
ax::SpriteFrame* previewAtlasFrame(const std::string& atlasPath, const std::string& frameName);
ax::SpriteFrame* previewTextureFrame(const std::string& path);
}  // namespace editor
