#include "documents/BehaviorTreeDocument.h"
#include "doctest/doctest.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>

namespace
{
namespace fs = std::filesystem;
using editor::BehaviorTreeDocument;

fs::path roundTripPath()
{
#ifdef _WIN32
    const auto* path = _wgetenv(L"AX_AI_TREE_ROUNDTRIP");
#else
    const auto* path = std::getenv("AX_AI_TREE_ROUNDTRIP");
#endif
    return path ? fs::path(path) : fs::path{};
}

class TreeFiles
{
public:
    TreeFiles()
    {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        m_path = fs::temp_directory_path() / ("behavior-tree-" + std::to_string(stamp));
        REQUIRE(fs::create_directory(m_path));
    }
    ~TreeFiles()
    {
        std::error_code ignored;
        fs::remove_all(m_path, ignored);
    }
    const fs::path& path() const { return m_path; }

private:
    fs::path m_path;
};

std::string readTreeFile(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

constexpr auto kSource = R"({"version":1,"id":7,"rootId":30,"name":"巡逻","nodes":[
    {"id":11,"kind":"Idle","cooldownMs":500},
    {"id":30,"kind":"Selector","children":[19]},
    {"id":19,"kind":"Sequence","children":[20,3,11],"editor":{"x":-2.5,"y":0,"comment":"备注"}},
    {"id":3,"kind":"HpBelowPercent","value":0},
    {"id":20,"kind":"LastActionIs","value":"Patrol","negate":true}
]})";
}  // namespace

TEST_SUITE("BehaviorTreeDocument")
{
    TEST_CASE("AX_AI_TREE_ROUNDTRIP edits a supplied monster.json copy" * doctest::skip(roundTripPath().empty()))
    {
        const auto supplied = roundTripPath();
        if (supplied.empty())
            return; // Also safe when doctest runs with --no-skip.

        const auto path = fs::canonical(supplied);
        const auto workspace = fs::absolute(__FILE__).parent_path().parent_path().parent_path();
        const auto original = workspace / "AxmolFighter-Config" / "ai_trees" / "monster.json";
        REQUIRE(fs::is_regular_file(original));
        REQUIRE_FALSE(fs::equivalent(path, original));

        BehaviorTreeDocument doc;
        REQUIRE_MESSAGE(doc.open(path), doc.lastError());
        REQUIRE_FALSE(doc.data().nodes.empty());
        auto& node = doc.data().nodes.front();
        node.comment += "行为树往返测试";
        node.positioned = true;
        node.x = node.x == 128.5f ? 256.5f : 128.5f;
        node.y = node.y == -64.25f ? 32.25f : -64.25f;
        doc.markDirty();
        const auto expected = doc.data();
        REQUIRE_MESSAGE(doc.save(), doc.lastError());
        BehaviorTreeDocument reopened;
        REQUIRE_MESSAGE(reopened.open(path), reopened.lastError());
        CHECK(reopened.data() == expected);
    }

    TEST_CASE("Round trip keeps source order, stable IDs, parameters and editor metadata")
    {
        TreeFiles files;
        const auto path = files.path() / "tree.json";
        std::ofstream(path) << kSource;
        CHECK(BehaviorTreeDocument::recognizes(path));
        BehaviorTreeDocument doc;
        REQUIRE(doc.open(path));
        const auto original = doc.data();
        REQUIRE(original.nodes.size() == 5);
        CHECK(original.id == 7);
        CHECK(original.name == "巡逻");
        CHECK(original.rootId == 30);
        CHECK(original.nodes[0].cooldownMs == 500);
        CHECK(original.nodes[1].id == 30);
        CHECK(original.nodes[2].children == std::vector<int>({20, 3, 11}));
        CHECK(original.nodes[2].positioned);
        CHECK(original.nodes[2].x == -2.5f);
        CHECK(original.nodes[2].comment == "备注");
        CHECK(original.nodes[4].negate);
        CHECK(original.nodes[4].action == "Patrol");
        REQUIRE(doc.save());
        REQUIRE(doc.open(path));
        CHECK(doc.data() == original);
        CHECK_FALSE(doc.isDirty());
    }

    TEST_CASE("Malformed and lossy sources leave the current document and history intact")
    {
        TreeFiles files;
        const auto path = files.path() / "tree.json";
        const auto other = files.path() / "other.json";
        std::ofstream(path) << kSource;
        std::ofstream(other) << "{}";
        CHECK_FALSE(BehaviorTreeDocument::recognizes(other));
        BehaviorTreeDocument doc;
        REQUIRE(doc.open(path));
        doc.data().name = "edited";
        doc.markDirty();
        const auto revision = doc.revision();
        for (const auto* field : {R"("extra":true)", R"("id":11)", R"("negate":false)", R"("editor":{"x":1})",
                                  R"("editor":{"color":1})", R"("editor":{"x":1e100,"y":0})"})
        {
            std::string json = kSource;
            json.insert(json.find("\"cooldownMs\""), std::string(field) + ",");
            std::ofstream(other) << json;
            CHECK_FALSE(doc.open(other));
            CHECK_FALSE(doc.lastError().empty());
            CHECK(doc.revision() == revision);
            CHECK(doc.path() == path);
            CHECK(doc.data().name == "edited");
        }
        REQUIRE(doc.undo());
        CHECK_FALSE(doc.isDirty());
    }

    TEST_CASE("Invalid edits cannot overwrite a file and transactions roll back or undo as one edit")
    {
        TreeFiles files;
        const auto path = files.path() / "tree.json";
        std::string message;
        REQUIRE(BehaviorTreeDocument::createDefaultFile(path, message));
        const auto bytes = readTreeFile(path);
        CHECK_FALSE(BehaviorTreeDocument::createDefaultFile(path, message));
        BehaviorTreeDocument doc;
        REQUIRE(doc.open(path));
        const auto original = doc.data();
        REQUIRE(doc.beginEditTransaction());
        CHECK_FALSE(doc.beginEditTransaction());
        doc.data().rootId = -1;
        doc.markDirty();
        CHECK_FALSE(doc.validate().empty());
        CHECK_FALSE(doc.save());
        CHECK(readTreeFile(path) == bytes);
        doc.cancelEditTransaction();
        CHECK(doc.validate().empty());
        CHECK(doc.data() == original);
        CHECK_FALSE(doc.canUndo());
        REQUIRE(doc.beginEditTransaction());
        doc.data().name = "new";
        doc.markDirty();
        doc.data().nodes.front().comment = "changed";
        doc.markDirty();
        doc.commitEditTransaction();
        REQUIRE(doc.save());
        REQUIRE(doc.undo());
        CHECK(doc.isDirty());
        CHECK(doc.data() == original);
        CHECK_FALSE(doc.canUndo());
        REQUIRE(doc.redo());
        CHECK_FALSE(doc.isDirty());
    }

    TEST_CASE("Default IDs avoid siblings and references are rechecked on save")
    {
        TreeFiles files;
        const auto dir = files.path() / "ai_trees";
        REQUIRE(fs::create_directory(dir));
        const auto path = dir / "parent.json";
        const auto child = dir / "child.json";
        CHECK(BehaviorTreeDocument::recognizes(path));
        std::string message;
        REQUIRE(BehaviorTreeDocument::createDefaultFile(child, message));
        REQUIRE(BehaviorTreeDocument::createDefaultFile(path, message));
        BehaviorTreeDocument doc, sibling;
        REQUIRE(sibling.open(child));
        REQUIRE(doc.open(path));
        CHECK(doc.data().id != sibling.data().id);
        doc.data().rootId = 10;
        doc.data().nodes = {{10, "Selector", {20}}, {20, "SubTree"}};
        doc.data().nodes.back().treeId = sibling.data().id;
        doc.markDirty();
        REQUIRE(doc.save());
        const auto saved = doc.data();
        REQUIRE(doc.open(path));
        CHECK(doc.data() == saved);
        const auto bytes = readTreeFile(path);
        doc.data().nodes.front().children = {30};
        doc.data().nodes.push_back({30, "Sequence", {20}});
        doc.markDirty();
        CHECK_FALSE(doc.save());
        REQUIRE(doc.undo());
        CHECK(doc.validate().empty());
        REQUIRE(fs::remove(child));
        CHECK_FALSE(doc.save());
        CHECK_FALSE(doc.validate().empty());
        CHECK(readTreeFile(path) == bytes);
    }
}
