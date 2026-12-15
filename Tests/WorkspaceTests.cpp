#include "TestTempDirectory.h"
#include "doctest/doctest.h"
#include "workspace/Workspace.h"
#include "3rd/vfs/VirtualFileSystem.h"

#include <filesystem>
#include <fstream>
#include <string>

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
