#include "runtime/axmol/PreviewFrames.h"

#include "2d/SpriteFrameCache.h"
#include "base/Director.h"
#include "core/ProjectSettings.h"
#include "renderer/Texture2D.h"
#include "renderer/TextureCache.h"

namespace editor
{
ax::SpriteFrame* previewAtlasFrame(const std::string& atlasPath, const std::string& frameName)
{
    const auto reference = ProjectSettings::previewReference(atlasPath);
    if (reference.empty())
        return nullptr;
    auto* cache = ax::SpriteFrameCache::getInstance();
    if (!cache->isSpriteFramesWithFileLoaded(reference))
        cache->addSpriteFramesWithFile(reference);
    return cache->getSpriteFrameByName(frameName);
}

ax::SpriteFrame* previewTextureFrame(const std::string& path)
{
    const auto reference = ProjectSettings::previewReference(path);
    if (reference.empty())
        return nullptr;
    auto* texture = ax::Director::getInstance()->getTextureCache()->addImage(reference);
    if (!texture)
        return nullptr;
    return ax::SpriteFrame::createWithTexture(texture, ax::Rect(0.0f, 0.0f, static_cast<float>(texture->getPixelsWide()),
                                                               static_cast<float>(texture->getPixelsHigh())));
}
}  // namespace editor
