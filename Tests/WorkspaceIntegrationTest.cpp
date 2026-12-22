#include "TestTempDirectory.h"
#include "asset_browser/AssetTreeScan.h"
#include "asset_browser/AssetWritePlan.h"
#include "documents/TextDocument.h"
#include "doctest/doctest.h"
#include "framework/documents/DocumentCloseService.h"
#include "workspace/Workspace.h"

#include <fstream>

namespace
{
class RestoreWorkspace
{
public:
    ~RestoreWorkspace() { workspace::publish(m_previous); }

private:
    std::shared_ptr<const workspace::Workspace> m_previous = workspace::current();
};
}

TEST_CASE("Workspace browser keeps UTF-8 identities and writes only to the selected source")
{
    namespace fs = std::filesystem;
    editor::test::TestTempDirectory temp;
    const auto root = fs::canonical(temp.file("."));
    const auto name = fs::u8path("\xe5\x8a\xa8\xe4\xbd\x9c.txt");
    const auto first = root / "client/art" / name;
    const auto second = root / "editable" / name;
    fs::create_directories(first.parent_path());
    fs::create_directories(second.parent_path());
    std::ofstream(first) << "client";
    std::ofstream(second) << "draft";
    std::string error;
    const auto mounts = workspace::Workspace::create(root / "Workspace.json",
        {{"client", "client", "/", false}, {"draft", "editable", "/art", true}}, error);
    REQUIRE_MESSAGE(mounts, error);
    RestoreWorkspace restore;
    workspace::publish(mounts);
    editor::AssetScanProgress progress;
    auto merged = editor::AssetTreeScan(mounts, std::nullopt, progress).scan(root / "client");
    CHECK(progress.total.load() == progress.completed.load());
    CHECK(progress.total.load() > 0);
    REQUIRE(merged->children.size() == 1);
    REQUIRE(merged->children.front()->children.size() == 1);
    const auto& visible = *merged->children.front()->children.front();
    CHECK(visible.relativePath == "art" / name);
    CHECK(visible.absolutePath == first);
    CHECK_FALSE(visible.writable());
    CHECK(visible.origins.size() == 2);
    auto individual = editor::AssetTreeScan(mounts, 1, progress).scan(root / "client");
    CHECK(progress.total.load() == progress.completed.load());
    CHECK(progress.total.load() > 0);
    REQUIRE(individual->children.size() == 1);
    const auto& hidden = *individual->children.front();
    CHECK(hidden.hiddenInMergedView());
    CHECK(hidden.writable());
    CHECK(hidden.absolutePath == second);
    editor::TextDocument document;
    REQUIRE(document.open(visible.absolutePath));
    CHECK(document.isReadOnly());
    document.content() = "forbidden";
    CHECK_FALSE(document.save());
    REQUIRE(document.open(hidden.absolutePath));
    document.content() = "saved";
    REQUIRE(document.save());
    REQUIRE(document.open(first));
    CHECK(document.content() == "client");
    REQUIRE(document.open(second));
    CHECK(document.content() == "saved");
}

TEST_CASE("Workspace application can be cancelled before switching snapshots")
{
    editor::DocumentRegistry registry;
    editor::DocumentCloseService close;
    int confirmations = 0;
    for (const auto choice : {editor::UnsavedChoice::Cancel, editor::UnsavedChoice::Discard})
    {
        close.request(registry, editor::DocumentIntent::ApplyWorkspace, editor::DocumentRegistry::npos,
                      [&] { ++confirmations; });
        REQUIRE(close.resolve(registry, choice));
        CHECK(confirmations == (choice == editor::UnsavedChoice::Cancel ? 0 : 1));
    }
}

TEST_CASE("Workspace creation respects the chosen mount and invalidates old dialogs")
{
    namespace fs = std::filesystem;
    editor::test::TestTempDirectory temp;
    const auto root = fs::canonical(temp.file("."));
    fs::create_directories(root / "base/art/sub");
    fs::create_directory(root / "first");
    fs::create_directory(root / "second");
    std::ofstream(root / "base/art/sub/used.txt") << "original";
    std::string message;
    const auto mounts = workspace::Workspace::create(root / "Workspace.json",
        {{"base", "base", "/", false}, {"first", "first", "/art", true}, {"second", "second", "/art", true}}, message);
    REQUIRE_MESSAGE(mounts, message);
    RestoreWorkspace restore;
    workspace::publish(mounts);
    editor::AssetWritePlan plan;
    plan.begin("art/sub", std::nullopt);
    REQUIRE(plan.destinations().size() == 2);
    plan.select(2);
    fs::path target;
    CHECK_FALSE(plan.prepareTarget({}, "used.txt", false, target, message));
    REQUIRE_MESSAGE(plan.prepareTarget({}, "new.txt", false, target, message), message);
    CHECK(target == root / "second/sub/new.txt");
    CHECK(fs::is_directory(target.parent_path()));
    CHECK_FALSE(fs::exists(root / "first/sub"));
    plan.begin("art/sub", 1);
    REQUIRE(plan.destinations().size() == 1);
    CHECK(plan.selected(1));
    workspace::publish({});
    CHECK_FALSE(plan.prepareTarget({}, "new.txt", false, target, message));
    CHECK_FALSE(fs::exists(root / "first/sub"));
}
