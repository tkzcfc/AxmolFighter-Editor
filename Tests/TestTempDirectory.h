#pragma once

#include <filesystem>
#include <string>
#include <system_error>

namespace editor::test
{
class TestTempDirectory
{
public:
    TestTempDirectory()
    {
        const auto root = std::filesystem::temp_directory_path();
        for (unsigned index = 0;; ++index)
        {
            m_path = root / ("axmol-editor-test-" + std::to_string(index));
            if (std::filesystem::create_directory(m_path))
                return;
        }
    }

    TestTempDirectory(const TestTempDirectory&) = delete;
    TestTempDirectory& operator=(const TestTempDirectory&) = delete;

    ~TestTempDirectory()
    {
        std::error_code ignored;
        std::filesystem::remove_all(m_path, ignored);
    }

    std::filesystem::path file(const std::filesystem::path& name) const { return m_path / name; }

private:
    std::filesystem::path m_path;
};
}  // namespace editor::test
