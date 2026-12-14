#pragma once

#include "scene/SceneTypes.h"

#include <string>

namespace ax
{
class Sprite;
}

namespace editor
{
void applySpriteBlendFunc(ax::Sprite& sprite, const std::string& blendSrc, const std::string& blendDst);
void applySpriteRenderSettings(ax::Sprite& sprite, const SpriteNodeData& data);
}  // namespace editor
