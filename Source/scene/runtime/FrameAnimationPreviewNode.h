#pragma once

#include "2d/Node.h"
#include "runtime/axmol/PreviewFrames.h"

#include <string>

namespace ax
{
class Node;
class Sprite;
}  // namespace ax

namespace editor
{
class FrameAnimationPreviewNode final : public ax::Node
{
public:
    static FrameAnimationPreviewNode* create(const std::string& aniPath,
                                             const AnimationPreviewVariables& variables,
                                             bool loop,
                                             bool playing,
                                             const std::string& blendSrc,
                                             const std::string& blendDst,
                                             std::string& error);

    bool configure(const std::string& aniPath,
                   const AnimationPreviewVariables& variables,
                   bool loop,
                   bool playing,
                   const std::string& blendSrc,
                   const std::string& blendDst,
                   std::string& error);

    void update(float delta) override;

private:
    bool init() override;
    void applyCurrentFrame();

    ax::Sprite* m_sprite = nullptr;
    PreviewFrames m_frames;
    std::string m_aniPath;
    AnimationPreviewVariables m_variables;
    std::string m_blendSrc;
    std::string m_blendDst;
    std::size_t m_currentFrame = 0;
    double m_elapsedMs         = 0.0;
    bool m_loop                = true;
    bool m_playing             = true;
};
}  // namespace editor
