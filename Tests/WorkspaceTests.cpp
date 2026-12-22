#include "TestTempDirectory.h"
#include "doctest/doctest.h"
#include "workspace/Workspace.h"
#include "3rd/vfs/VirtualFileSystem.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{
namespace fs = std::filesystem;
using workspace::Workspace;
}  // namespace

TEST_CASE("Workspace resolves in project order and creates only absent keys")
{
    editor::test::TestTempDirectory files;
    const auto root = fs::canonical(files.file("."));
    fs::create_directories(root / "base/art");
    fs::create_directory(root / "first");
    fs::create_directory(root / "second");
    std::ofstream(root / "base/art/item") << "base";
    std::ofstream(root / "second/item") << "second";
    std::ofstream(root / "base/art/locked") << "locked";
    std::string error;
    const auto ws = Workspace::create(
        root / "Workspace.json",
        {{"base", "base", "/", false}, {"first", "first", "/art", true}, {"second", "second", "/art", true}}, error);
    REQUIRE_MESSAGE(ws, error);
    const auto sources = ws->sources("/art/item");
    REQUIRE(sources.size() == 2);
    CHECK(sources[0].index == 0);
    CHECK_FALSE(sources[0].writable);
    CHECK(sources[1].index == 2);
    CHECK(sources[1].writable);
    CHECK(ws->resolve("/art/item") == root / "base/art/item");
    std::string bytes;
    CHECK(ws->vfs().readFile("/art/item", bytes) == vfs::Error::OK);
    CHECK(bytes == "base");
    CHECK(ws->targets("/art/item").empty());
    CHECK_FALSE(ws->canWrite(root / "first/locked"));
    CHECK_FALSE(ws->canWrite(root / "base/art/new"));
    CHECK(ws->canWrite(root / "second/item"));
    CHECK(ws->targets("/artist/new").empty());
    const std::string key = "/art/sub/\xe5\x9b\xbe";
    const auto targets = ws->targets(key);
    REQUIRE(targets.size() == 2);
    CHECK(targets[0].index == 1);
    CHECK(targets[1].index == 2);
    const auto file = root / fs::u8path("first/sub/\xe5\x9b\xbe");
    CHECK(targets[0].path == file);
    CHECK(ws->canWrite(targets[0].path));
    CHECK(ws->keyFor(targets[0].path) == key);
    fs::create_directory(file.parent_path());
    CHECK(ws->keyFor(file.parent_path()) == "/art/sub");
    std::ofstream(file, std::ios::binary) << "unicode";
    REQUIRE(fs::is_regular_file(file));
    CHECK(ws->resolve(key) == file);
    CHECK(ws->keyFor(file) == key);
    CHECK(ws->targets(key).empty());
    CHECK(ws->vfs().readFile(key, bytes) == vfs::Error::OK);
    CHECK(bytes == "unicode");
}

TEST_CASE("Workspace validates mounts and rejects unsafe or noncanonical paths")
{
    editor::test::TestTempDirectory files;
    const auto project = files.file("Workspace.json");
    fs::create_directory(files.file("data"));
    fs::create_directory(files.file("other"));
    std::string error;
    CHECK_FALSE(Workspace::create(project, {}, error));
    CHECK_FALSE(Workspace::create(project, {{"a", "missing", "/", true}}, error));
    CHECK_FALSE(Workspace::create(project, {{"a", "data", "relative", true}}, error));
    CHECK_FALSE(Workspace::create(project, {{"a", "data", "/", true}, {"a", "other", "/", true}}, error));
    CHECK_FALSE(Workspace::create(project, {{"a", "data", "/", true}, {"b", "data", "/ro", false}}, error));
    const auto ws = Workspace::create(project, {{"a", "data", "/", true}}, error);
    REQUIRE_MESSAGE(ws, error);
    for (const auto key : {"relative", "//share", "/../other", "/a/../b", "/a\\b", "/C:/x", "/\xff"})
    {
        CHECK(ws->targets(key).empty());
        CHECK(ws->sources(key).empty());
        CHECK(ws->resolve(key).empty());
    }
    CHECK_FALSE(ws->canWrite(files.file("data/../other/new")));
    CHECK_FALSE(ws->canWrite(files.file("data-extra/new")));
    std::error_code ec;
    fs::create_directory_symlink(files.file("other"), files.file("data/link"), ec);
    if (!ec)
    {
        std::ofstream(files.file("other/existing")) << "external";
        CHECK_FALSE(ws->canWrite(files.file("data/link/new")));
        CHECK(ws->targets("/link/new").empty());
        CHECK(ws->resolve("/link/existing").empty());
        CHECK(ws->sources("/link/existing").empty());
        CHECK(ws->keyFor(files.file("data/link/existing")).empty());
        fs::create_symlink(files.file("other/missing"), files.file("data/dangling"), ec);
        if (!ec)
            CHECK_FALSE(ws->canWrite(files.file("data/dangling")));
    }
}

namespace
{
void requireSameSources(const std::vector<workspace::Source>& actual, const std::vector<workspace::Source>& expected)
{
    REQUIRE(actual.size() == expected.size());
    for (std::size_t index = 0; index < actual.size(); ++index)
    {
        CHECK(actual[index].index == expected[index].index);
        CHECK(actual[index].path == expected[index].path);
        CHECK(actual[index].writable == expected[index].writable);
    }
}

std::vector<workspace::Source> childSources(const std::vector<workspace::ChildSource>& children)
{
    std::vector<workspace::Source> result;
    for (const auto& child : children)
        result.push_back(child.source);
    return result;
}
}  // namespace

TEST_CASE("Workspace lists a directory with the same sources as per-key queries")
{
    editor::test::TestTempDirectory files;
    const auto root = fs::canonical(files.file("."));
    fs::create_directories(root / "base/art/sub");
    fs::create_directories(root / "overlay/art/mixed");
    fs::create_directories(root / "overlay/art/bad:dir");
    fs::create_directories(root / "extra");
    fs::create_directories(root / "outside");
    std::ofstream(root / "base/art/common.txt") << "base";
    std::ofstream(root / "base/art/mixed") << "file";
    std::ofstream(root / "overlay/art/common.txt") << "overlay";
    std::ofstream(root / "overlay/art/only.txt") << "only";
    std::ofstream(root / "overlay/art/bad:name.txt") << "invalid";
    std::ofstream(root / "overlay/art/trailing.") << "invalid";
    std::ofstream(root / "outside/external.txt") << "external";
    std::error_code ec;
    fs::create_symlink(root / "outside/external.txt", root / "base/art/link.txt", ec);
    fs::create_directory_symlink(root / "outside", root / "base/art/link-dir", ec);
    std::string error;
    const auto ws = Workspace::create(
        root / "Workspace.json",
        {{"base", "base", "/", false}, {"overlay", "overlay", "/", true}, {"extra", "extra", "/art/extra", true}},
        error);
    REQUIRE_MESSAGE(ws, error);

    const auto listing = ws->listDirectory("/art");
    requireSameSources(listing.sources, ws->sources("/art"));
    REQUIRE(listing.sources.size() == 2);
    REQUIRE(listing.children.size() == 5);
    for (const auto& [name, children] : listing.children)
        requireSameSources(childSources(children), ws->sources("/art/" + name));

    const auto& common = listing.children.at("common.txt");
    REQUIRE(common.size() == 2);
    CHECK(common[0].source.index == 0);
    CHECK(common[1].source.index == 1);
    CHECK(common[0].kind == workspace::EntryKind::File);
    CHECK(listing.children.at("only.txt").size() == 1);
    const auto& mixed = listing.children.at("mixed");
    REQUIRE(mixed.size() == 2);
    CHECK(mixed[0].kind == workspace::EntryKind::File);
    CHECK(mixed[1].kind == workspace::EntryKind::Directory);
    CHECK(listing.children.at("sub").front().kind == workspace::EntryKind::Directory);
    const auto& extra = listing.children.at("extra");
    REQUIRE(extra.size() == 1);
    CHECK(extra.front().source.index == 2);
    CHECK(extra.front().source.path == root / "extra");
    CHECK(extra.front().kind == workspace::EntryKind::Directory);
    for (const auto* name : {"link.txt", "link-dir", "bad:name.txt", "bad:dir", "trailing."})
        CHECK(listing.children.find(name) == listing.children.end());

    const auto top = ws->listDirectory("/");
    requireSameSources(top.sources, ws->sources("/"));
    requireSameSources(childSources(top.children.at("art")), ws->sources("/art"));
    const auto missing = ws->listDirectory("/missing");
    CHECK(missing.sources.empty());
    CHECK(missing.children.empty());
    CHECK(ws->listDirectory("/art/invalid:name").children.empty());
}

TEST_CASE("Workspace local configuration replaces mounts and published snapshots survive swaps")
{
    editor::test::TestTempDirectory files;
    const auto project = files.file("Workspace.json");
    fs::create_directory(files.file("data"));
    std::ofstream(project) << R"({"mounts":[{"id":"base","directory":"data","point":"/","writable":false}]})";
    std::string error;
    const auto base = Workspace::load(project, true, error);
    REQUIRE_MESSAGE(base, error);
    const auto custom = Workspace::create(project, {{"custom", "data", "/custom", true}}, error);
    REQUIRE_MESSAGE(custom, error);
    REQUIRE_MESSAGE(base->saveLocal(error), error);
    REQUIRE_MESSAGE(custom->saveLocal(error), error);
    const auto local = Workspace::load(project, true, error);
    REQUIRE_MESSAGE(local, error);
    REQUIRE(local->mounts().size() == 1);
    CHECK(local->mounts()[0].id == "custom");
    CHECK(local->mounts()[0].directory == fs::canonical(files.file("data")));
    CHECK(local->mounts()[0].writable);
    std::ofstream(files.file("Workspace.local.json")) << R"({"mounts":[{}]})";
    CHECK_FALSE(Workspace::load(project, true, error));
    CHECK_FALSE(error.empty());
    const auto official = Workspace::load(project, false, error);
    REQUIRE_MESSAGE(official, error);
    CHECK(official->mounts()[0].id == "base");
    const auto previous = workspace::current();
    workspace::publish(base);
    const auto retained = workspace::current();
    workspace::publish(local);
    CHECK(workspace::current() == local);
    CHECK(retained == base);
    workspace::publish(previous);
}
