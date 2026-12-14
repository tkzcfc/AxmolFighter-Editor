#include "animation/AnimationPreviewController.h"

#include "2d/Node.h"
#include "2d/RenderTexture.h"
#include "2d/Sprite.h"
#include "core/ProjectSettings.h"
#include "documents/AniDocument.h"
#include "documents/BoxDocument.h"
#include "spine/SafeSkeletonAnimation.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace editor
{
namespace
{
// 与导出的 durationMsCovering 一致：向上取整到毫秒，可以比动画长，不能短。
std::int32_t spineDurationCoveringMs(float seconds)
{
    const double milliseconds = static_cast<double>(seconds) * 1000.0;
    return std::max<std::int32_t>(1, static_cast<std::int32_t>(std::ceil(milliseconds - 1e-4)));
}

std::filesystem::path resolvePreviewPath(const std::string& path, const ProjectSettings& settings)
{
    std::filesystem::path resolved(path);
    if (!resolved.is_absolute())
        resolved = settings.resolvedResourceRoot() / resolved;
    return resolved.lexically_normal();
}
}  // namespace

AnimationPreviewController::~AnimationPreviewController()
{
    reset();
}

void AnimationPreviewController::reset()
{
    m_frames.clear();
    clearSpine();
    m_kind = BoxPreviewKind::None;
    m_path.clear();
    m_atlasPath.clear();
    m_spineAnimation.clear();
    m_boundaries.clear();
    m_timeMs = 0;
    m_frameIndex = 0;
    m_spineDurationMs = 0;
    m_spineAnimations.clear();
    m_error.clear();
}

bool AnimationPreviewController::load(const BoxDocument& boxDocument, const ProjectSettings& settings)
{
    const BoxPreviewData& preview = boxDocument.data().preview;
    if (preview.kind == BoxPreviewKind::None)
    {
        reset();
        return false;
    }
    if (preview.kind == BoxPreviewKind::Ani && preview.path.empty())
    {
        reset();
        m_kind = BoxPreviewKind::Ani;
        m_error = "Select an ANI preview asset.";
        return false;
    }
    if (preview.kind == BoxPreviewKind::Spine && (preview.path.empty() || preview.atlasPath.empty()))
    {
        reset();
        m_kind = BoxPreviewKind::Spine;
        m_error = "Select a Spine JSON and atlas preview asset.";
        return false;
    }

    const std::filesystem::path path = resolvePreviewPath(preview.path, settings);
    const std::filesystem::path atlasPath = preview.kind == BoxPreviewKind::Spine
                                                ? resolvePreviewPath(preview.atlasPath, settings)
                                                : std::filesystem::path{};

    // 同资源仅切换 Spine 动画名：不得 reset/销毁 RenderTexture（可能仍有挂起的 begin/end 命令）
    if (preview.kind == BoxPreviewKind::Spine && m_kind == BoxPreviewKind::Spine && path == m_path &&
        atlasPath == m_atlasPath && m_spine != nullptr)
    {
        if (preview.animation == m_spineAnimation)
            return isLoaded();
        return setSpineAnimation(preview.animation);
    }

    if (preview.kind == m_kind && path == m_path && atlasPath == m_atlasPath && preview.animation == m_spineAnimation)
        return isLoaded();

    reset();
    if (preview.kind == BoxPreviewKind::Ani)
        return loadAni(path);
    return loadSpine(path, atlasPath, preview.animation);
}

bool AnimationPreviewController::loadAni(const std::filesystem::path& path)
{
    AniDocument document;
    if (!document.open(path))
    {
        m_error = document.lastError();
        return false;
    }
    auto& frames = document.animation().frames;
    if (frames.empty())
    {
        m_error = "Preview ANI contains no frames.";
        return false;
    }

    PreviewFrames loadedFrames;
    loadedFrames.reserve(frames.size());
    for (auto& frameData : frames)
    {
        ax::SpriteFrame* frame = nullptr;
        if (frameData.sourceType == AnimationFrameSourceType::SpriteFrame)
        {
            frame = previewAtlasFrame(frameData.atlasPath, frameData.frameName);
        }
        else
        {
            const bool isTemplate = frameData.sourceType == AnimationFrameSourceType::Template;
            std::string resolvedPath;
            if (isTemplate && !document.resolveTemplatePath(frameData.templatePath, resolvedPath, m_error))
                return false;
            frame = previewTextureFrame(isTemplate ? resolvedPath : frameData.path);
        }
        if (!frame)
        {
            m_error = "Unable to load ANI preview frame.";
            return false;
        }
        loadedFrames.push_back({frame, std::move(frameData)});
    }

    m_frames = std::move(loadedFrames);
    m_kind = BoxPreviewKind::Ani;
    m_path = path;
    m_boundaries.reserve(m_frames.size() + 1);
    m_boundaries.push_back(0);
    for (const auto& frame : m_frames)
        m_boundaries.push_back(m_boundaries.back() + frame.delayMs());
    m_error.clear();
    updateFrameFromTime();
    return true;
}

bool AnimationPreviewController::loadSpine(const std::filesystem::path& jsonPath,
                                           const std::filesystem::path& atlasPath,
                                           const std::string& animationName)
{
    m_kind = BoxPreviewKind::Spine;
    m_path = jsonPath;
    m_atlasPath = atlasPath;
    m_spineAnimation = animationName;
    if (jsonPath.empty() || atlasPath.empty())
    {
        m_error = "Select a Spine JSON and atlas preview asset.";
        return false;
    }
    m_spineRoot = ax::Node::create();
    if (!m_spineRoot)
    {
        m_error = "Failed to create Spine preview root.";
        return false;
    }
    m_spineRoot->retain();
    m_spineRoot->onEnter();
    m_spineRoot->onEnterTransitionDidFinish();

    auto [spineError, spineNode] =
        createSafeSkeletonAnimation(jsonPath.generic_string(), atlasPath.generic_string());
    if (!isEditorSpineNode(spineNode))
    {
        m_error = spineError.empty() ? ("Failed to load Spine preview: " + jsonPath.generic_string()) : spineError;
        return false;
    }
    m_spine = spineNode;
    spineSetUpdateOnlyIfVisible(m_spine, false);
    m_spineRoot->addChild(m_spine);

    collectSpineAnimations(m_spine, m_spineAnimations);
    if (m_spineAnimations.empty())
    {
        m_error = "Spine preview contains no animations.";
        return false;
    }
    if (animationName.empty())
    {
        m_error = "Select a Spine preview animation.";
        return false;
    }
    if (!spineHasAnimation(m_spine, animationName))
    {
        m_error = "Spine preview animation was not found: " + animationName;
        return false;
    }

    if (!spineSetAnimation(m_spine, 0, animationName, false))
    {
        m_error = "Failed to select Spine preview animation: " + animationName;
        return false;
    }
    spineKeepCurrentTrackAlive(m_spine, 0);
    m_spineDurationMs = spineDurationCoveringMs(spineAnimationDuration(m_spine, animationName));
    m_error.clear();
    setTime(0);
    return true;
}

bool AnimationPreviewController::setSpineAnimation(const std::string& animationName)
{
    if (!m_spine || !isSpine())
    {
        m_error = "Spine preview is not loaded.";
        return false;
    }
    if (animationName.empty())
    {
        m_error = "Select a Spine preview animation.";
        return false;
    }
    if (!spineHasAnimation(m_spine, animationName))
    {
        m_error = "Spine preview animation was not found: " + animationName;
        return false;
    }

    if (!spineSetAnimation(m_spine, 0, animationName, false))
    {
        m_error = "Failed to select Spine preview animation: " + animationName;
        return false;
    }
    spineKeepCurrentTrackAlive(m_spine, 0);
    m_spineAnimation  = animationName;
    m_spineDurationMs = spineDurationCoveringMs(spineAnimationDuration(m_spine, animationName));
    m_error.clear();
    setTime(0);
    return true;
}

void AnimationPreviewController::setTime(std::int32_t timeMs)
{
    m_timeMs = std::max(0, timeMs);
    if (isAni())
    {
        m_timeMs = std::min(m_timeMs, std::max(0, durationMs() - 1));
        updateFrameFromTime();
        return;
    }
    if (!m_spine || !isSpine())
        return;

    if (m_timeMs > m_spineDurationMs)
    {
        m_spine->setVisible(false);
        return;
    }
    m_spine->setVisible(true);
    spineSeekCurrentTrack(m_spine, 0, static_cast<float>(m_timeMs) / 1000.0f);
    spineUpdate(m_spine, 0.0f);
}

bool AnimationPreviewController::isLoaded() const
{
    return isAni() ? !m_frames.empty() : isSpine() && m_spine != nullptr && m_spineDurationMs > 0;
}

bool AnimationPreviewController::isAni() const { return m_kind == BoxPreviewKind::Ani; }
bool AnimationPreviewController::isSpine() const { return m_kind == BoxPreviewKind::Spine; }
std::int32_t AnimationPreviewController::timeMs() const { return m_timeMs; }
std::int32_t AnimationPreviewController::durationMs() const
{
    if (isSpine())
        return m_spineDurationMs;
    return m_boundaries.empty() ? 0 : m_boundaries.back();
}
std::size_t AnimationPreviewController::frameIndex() const { return m_frameIndex; }
const std::vector<std::int32_t>& AnimationPreviewController::frameBoundaries() const { return m_boundaries; }
ax::SpriteFrame* AnimationPreviewController::currentFrame() const
{
    return m_frameIndex < m_frames.size() ? m_frames[m_frameIndex].spriteFrame.get() : nullptr;
}
const AnimationFrameData* AnimationPreviewController::currentFrameData() const
{
    return m_frameIndex < m_frames.size() ? &m_frames[m_frameIndex].data : nullptr;
}
const std::vector<std::string>& AnimationPreviewController::spineAnimations() const { return m_spineAnimations; }

void AnimationPreviewController::renderSpine(const SceneCanvasFrame& frame)
{
    if (!m_spineRoot || !m_spine)
        return;

    auto* texture = m_spineRenderTarget.ensure(frame.canvasSize.x, frame.canvasSize.y);
    if (!texture)
        return;

    m_spineRoot->setContentSize(ax::Size(frame.canvasSize.x, frame.canvasSize.y));
    m_spine->setPosition(ax::Vec2(frame.canvasSize.x * 0.5f + frame.pan.x, frame.canvasSize.y * 0.5f - frame.pan.y));
    m_spine->setScale(frame.zoom);
    texture->beginWithClear(0.0f, 0.0f, 0.0f, 0.0f);
    m_spineRoot->visit();
    texture->end();
}

ax::Sprite* AnimationPreviewController::spineRenderSprite() const
{
    auto* texture = m_spineRenderTarget.texture();
    return texture ? texture->getSprite() : nullptr;
}
int AnimationPreviewController::spineRenderTextureRequestedWidth() const { return m_spineRenderTarget.size().requestedWidth; }
int AnimationPreviewController::spineRenderTextureRequestedHeight() const { return m_spineRenderTarget.size().requestedHeight; }
int AnimationPreviewController::spineRenderTextureCapacityWidth() const { return m_spineRenderTarget.size().capacityWidth; }
int AnimationPreviewController::spineRenderTextureCapacityHeight() const { return m_spineRenderTarget.size().capacityHeight; }
const std::string& AnimationPreviewController::error() const { return m_error; }

void AnimationPreviewController::clearSpine()
{
    m_spineRenderTarget.reset();

    if (m_spineRoot)
    {
        if (m_spineRoot->isRunning())
        {
            m_spineRoot->onExitTransitionDidStart();
            m_spineRoot->onExit();
        }
        m_spineRoot->removeAllChildrenWithCleanup(true);
        m_spineRoot->release();
    }
    m_spineRoot = nullptr;
    m_spine = nullptr;
}

void AnimationPreviewController::updateFrameFromTime()
{
    if (m_boundaries.size() < 2)
    {
        m_frameIndex = 0;
        return;
    }
    const auto it = std::upper_bound(m_boundaries.begin(), m_boundaries.end(), m_timeMs);
    m_frameIndex = static_cast<std::size_t>(std::max<std::ptrdiff_t>(0, (it - m_boundaries.begin()) - 1));
    m_frameIndex = std::min(m_frameIndex, m_frames.size() - 1);
}
}  // namespace editor
