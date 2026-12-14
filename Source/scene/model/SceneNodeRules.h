#pragma once

#include <string>
#include <vector>

namespace editor
{
inline constexpr const char* kObjectSourceTexture = "Texture";
inline constexpr const char* kObjectSourceSpriteFrame = "SpriteFrame";
inline constexpr const char* kObjectValueInt = "Int";
inline constexpr const char* kObjectValueString = "String";
inline constexpr const char* kObjectValueFloat = "Float";

const std::vector<std::string>& spriteRenderTypeNames();
const std::vector<std::string>& spriteBlendFactorNames();
std::string normalizeSpriteRenderType(const std::string& value);
std::string normalizeSpriteBlendFactor(const std::string& value, const std::string& fallback);
std::string normalizePreviewSourceType(const std::string& value);
std::string normalizeObjectValueType(const std::string& value);
bool validPreviewVariableName(const std::string& name);
}  // namespace editor
