#include "scene/model/SceneNodeRules.h"

namespace editor
{
const std::vector<std::string>& spriteRenderTypeNames()
{
    static const std::vector<std::string> names = {"Simple", "Tiled", "Sliced"};
    return names;
}

const std::vector<std::string>& spriteBlendFactorNames()
{
    static const std::vector<std::string> names = {"ZERO",
                                                   "ONE",
                                                   "SRC_COLOR",
                                                   "ONE_MINUS_SRC_COLOR",
                                                   "SRC_ALPHA",
                                                   "ONE_MINUS_SRC_ALPHA",
                                                   "DST_COLOR",
                                                   "ONE_MINUS_DST_COLOR",
                                                   "DST_ALPHA",
                                                   "ONE_MINUS_DST_ALPHA",
                                                   "SRC_ALPHA_SATURATE",
                                                   "BLEND_COLOR",
                                                   "CONSTANT_ALPHA",
                                                   "ONE_MINUS_CONSTANT_ALPHA"};
    return names;
}

std::string normalizeSpriteRenderType(const std::string& value)
{
    if (value == "Tiled" || value == "Sliced")
        return value;
    return "Simple";
}

std::string normalizeSpriteBlendFactor(const std::string& value, const std::string& fallback)
{
    if (value.empty())
        return fallback;

    for (const std::string& name : spriteBlendFactorNames())
    {
        if (value == name)
            return value;
    }
    return fallback;
}

std::string normalizePreviewSourceType(const std::string& value)
{
    return value == kObjectSourceSpriteFrame ? kObjectSourceSpriteFrame : kObjectSourceTexture;
}

std::string normalizeObjectValueType(const std::string& value)
{
    if (value == kObjectValueInt || value == kObjectValueFloat)
        return value;
    return kObjectValueString;
}

bool validPreviewVariableName(const std::string& name)
{
    return !name.empty() && name.find('{') == std::string::npos && name.find('}') == std::string::npos;
}
}  // namespace editor
