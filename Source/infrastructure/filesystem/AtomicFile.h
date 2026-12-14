#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace editor
{
enum class PublishMode
{
    Replace,
    CreateNew
};

// Replace may also create a missing file. CreateNew fails if the destination already exists.
bool publishFile(const std::filesystem::path& file, std::string_view bytes, PublishMode mode, std::string& error);
}  // namespace editor
