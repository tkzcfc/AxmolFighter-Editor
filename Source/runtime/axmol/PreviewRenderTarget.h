#pragma once

namespace ax
{
class RenderTexture;
}

namespace editor
{
struct PreviewRenderSize
{
    int requestedWidth = 0;
    int requestedHeight = 0;
    int capacityWidth = 0;
    int capacityHeight = 0;

    bool request(float width, float height);
    void clearCapacity();
    void reset() { *this = {}; }
};

class PreviewRenderTarget final
{
public:
    enum class ReleasePolicy
    {
        ReleaseOnly,
        CleanRendererFirst
    };

    explicit PreviewRenderTarget(ReleasePolicy policy) : m_policy(policy) {}
    ~PreviewRenderTarget();
    PreviewRenderTarget(const PreviewRenderTarget&) = delete;
    PreviewRenderTarget& operator=(const PreviewRenderTarget&) = delete;

    ax::RenderTexture* ensure(float width, float height);
    void reset();
    ax::RenderTexture* texture() const { return m_texture; }
    const PreviewRenderSize& size() const { return m_size; }

private:
    void releaseTexture();

    ReleasePolicy m_policy;
    ax::RenderTexture* m_texture = nullptr;
    PreviewRenderSize m_size;
};
}  // namespace editor
