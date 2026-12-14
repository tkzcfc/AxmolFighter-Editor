#include "TestTempDirectory.h"
#include "doctest/doctest.h"
#include "infrastructure/filesystem/AtomicFile.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace
{
namespace fs = std::filesystem;
using editor::publishFile;
using editor::PublishMode;

std::string publishedBytes(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    REQUIRE(input.is_open());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void checkNoStagingFiles(const fs::path& target)
{
    for (const auto& entry : fs::directory_iterator(target.parent_path()))
        CHECK(entry.path() == target);
}
}  // namespace

TEST_CASE("AtomicFile replaces all bytes including binary and empty content")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("payload.bin");
    std::string error;
    REQUIRE_MESSAGE(publishFile(path, "long original payload", PublishMode::Replace, error), error);
    CHECK(publishedBytes(path) == "long original payload");
    const std::string binary("A\0\r\n\xff", 5);
    REQUIRE_MESSAGE(publishFile(path, binary, PublishMode::Replace, error), error);
    CHECK(publishedBytes(path) == binary);
    checkNoStagingFiles(path);

    REQUIRE_MESSAGE(publishFile(path, {}, PublishMode::Replace, error), error);
    CHECK(publishedBytes(path).empty());
    checkNoStagingFiles(path);
}

TEST_CASE("AtomicFile exclusive creation preserves an existing file and cleans up")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("existing.txt");
    std::string error;
    REQUIRE_MESSAGE(publishFile(path, "original", PublishMode::CreateNew, error), error);
    error.clear();
    CHECK_FALSE(publishFile(path, "replacement", PublishMode::CreateNew, error));
    CHECK_FALSE(error.empty());
    CHECK(publishedBytes(path) == "original");
    checkNoStagingFiles(path);
}

TEST_CASE("AtomicFile cannot replace a directory and leaves no staging files")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("target");
    REQUIRE(fs::create_directory(path));
    std::string error;
    CHECK_FALSE(publishFile(path, "replacement", PublishMode::Replace, error));
    CHECK_FALSE(error.empty());
    REQUIRE(fs::is_directory(path));
    CHECK(fs::is_empty(path));
    checkNoStagingFiles(path);
}
