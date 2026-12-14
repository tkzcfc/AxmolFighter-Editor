#include "runtime/axmol/PreviewRenderTarget.h"

#include "2d/RenderTexture.h"
#include "base/Director.h"
#include "renderer/Renderer.h"

#include <algorithm>
#include <cmath>

namespace editor
{
namespace
{
int expandedCapacity(int requested, int current)
{
    constexpr int kGranularity = 256;
    if (requested <= current)
        return current;
    const int grown = static_cast<int>(std::ceil(current * 1.5f));
    return ((std::max(requested, grown) + kGranularity - 1) / kGranularity) * kGranularity;
}
}  // namespace

bool PreviewRenderSize::request(float width, float height)
{
    requestedWidth = std::max(1, static_cast<int>(std::ceil(width)));
    requestedHeight = std::max(1, static_cast<int>(std::ceil(height)));
    if (requestedWidth <= capacityWidth && requestedHeight <= capacityHeight)
        return false;
    capacityWidth = expandedCapacity(requestedWidth, capacityWidth);
    capacityHeight = expandedCapacity(requestedHeight, capacityHeight);
    return true;
}

void PreviewRenderSize::clearCapacity()
{
    capacityWidth = 0;
    capacityHeight = 0;
}

PreviewRenderTarget::~PreviewRenderTarget()
{
    reset();
}

ax::RenderTexture* PreviewRenderTarget::ensure(float width, float height)
{
    if (!m_size.request(width, height))
        return m_texture;

    releaseTexture();
    m_texture = ax::RenderTexture::create(m_size.capacityWidth, m_size.capacityHeight, ax::backend::PixelFormat::RGBA8, false);
    if (m_texture)
        m_texture->retain();
    else
        m_size.clearCapacity();
    return m_texture;
}

void PreviewRenderTarget::releaseTexture()
{
    if (!m_texture)
        return;

    // Spine 的 begin/end 命令可能仍在队列中，释放纹理前必须清除这些引用。
    if (m_policy == ReleasePolicy::CleanRendererFirst)
    {
        if (ax::Director* director = ax::Director::getInstance())
        {
            if (ax::Renderer* renderer = director->getRenderer())
                renderer->clean();
        }
    }
    m_texture->release();
    m_texture = nullptr;
}

void PreviewRenderTarget::reset()
{
    releaseTexture();
    m_size.reset();
}
}  // namespace editor
