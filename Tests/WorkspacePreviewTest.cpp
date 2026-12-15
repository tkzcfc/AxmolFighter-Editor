#include "TestTempDirectory.h"
#include "core/ProjectSettings.h"
#include "doctest/doctest.h"
#include "workspace/Workspace.h"

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

namespace
{
class RestorePreviewWorkspace
{
public:
    ~RestorePreviewWorkspace() { workspace::publish(m_previous); }

private:
    std::shared_ptr<const workspace::Workspace> m_previous = workspace::current();
};
}  // namespace

TEST_CASE("Preview references preserve UTF-8 keys and resolve each dependent file by mount priority")
{
    namespace fs = std::filesystem;
    using editor::ProjectSettings;
    editor::test::TestTempDirectory temporary;
    const auto root = fs::canonical(temporary.file("."));
    const std::string name = "\xe5\x8a\xa8\xe4\xbd\x9c.ani";
    const auto original = root / "content/art" / fs::u8path(name);
    const auto overrideFile = root / "draft" / fs::u8path(name);
    fs::create_directories(original.parent_path());
    fs::create_directories(overrideFile.parent_path());
    std::ofstream(original) << "original";
    std::ofstream(overrideFile) << "override";
    std::ofstream(root / "content/art/hero.atlas") << "hero.png";
    std::ofstream(root / "draft/hero.png") << "page";
    std::string error;
    const auto snapshot = workspace::Workspace::create(root / "Workspace.json",
        {{"overlay", "draft", "/art", true}, {"content", "content", "/", false}}, error);
    REQUIRE_MESSAGE(snapshot, error);
    RestorePreviewWorkspace restore;
    workspace::publish(snapshot);

    CHECK(ProjectSettings{}.resolvedResourceRoot() == root / "content");
    CHECK(ProjectSettings::previewReference("art\\" + name) == "/art/" + name);
    CHECK(ProjectSettings::previewFile("art/" + name) == overrideFile);
    const auto physical = original.generic_u8string();
    CHECK(ProjectSettings::previewFile(std::string(physical.begin(), physical.end())) == overrideFile);
    const auto atlas = ProjectSettings::previewReference("art/hero.atlas");
    REQUIRE(atlas == "/art/hero.atlas");
    CHECK(ProjectSettings::previewFile(atlas) == root / "content/art/hero.atlas");
    CHECK(ProjectSettings::previewFile(atlas.substr(0, atlas.rfind('/') + 1) + "hero.png") == root / "draft/hero.png");
    CHECK(ProjectSettings::previewReference("../art/hero.atlas").empty());
    CHECK(ProjectSettings::previewFile("art/missing.ani").empty());
}
