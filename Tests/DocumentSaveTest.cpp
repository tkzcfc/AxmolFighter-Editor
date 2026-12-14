#include "TestTempDirectory.h"
#include "doctest/doctest.h"
#include "documents/AniDocument.h"
#include "documents/BehaviorTreeDocument.h"
#include "documents/BoxDocument.h"
#include "documents/LayerDocument.h"
#include "documents/MotionDocument.h"
#include "documents/TextDocument.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <type_traits>

namespace
{
namespace fs = std::filesystem;

std::string savedBytes(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    REQUIRE(input.is_open());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

template <class Document, class Edit, class Verify>
void checkSaveRetry(const fs::path& name, Edit edit, Verify verify)
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file(name);
    const auto backup = files.file("original.bak");
    std::string message;
    if constexpr (requires { Document::createDefaultFile(path, message); })
    {
        REQUIRE_MESSAGE(Document::createDefaultFile(path, message), message);
    }
    else
    {
        std::ofstream output(path, std::ios::binary);
        REQUIRE(output.good());
    }

    Document doc;
    REQUIRE_MESSAGE(doc.open(path), doc.lastError());
    if constexpr (std::is_same_v<Document, editor::TextDocument>)
        CHECK(doc.content().empty());
    CHECK_FALSE(doc.isDirty());
    edit(doc);
    doc.markDirty();
    REQUIRE(doc.isDirty());

    const auto checkFailedReload = [&] {
        REQUIRE_FALSE(doc.open(path));
        CHECK_FALSE(doc.lastError().empty());
        CHECK(doc.path() == path);
        CHECK(doc.isDirty());
        verify(doc);
    };
    fs::rename(path, backup);
    checkFailedReload();
    if constexpr (!std::is_same_v<Document, editor::TextDocument>)
    {
        std::ofstream output(path, std::ios::binary);
        output << "{";
        output.close();
        REQUIRE(output.good());
        checkFailedReload();
        REQUIRE(fs::remove(path));
    }

    // A directory blocks replacement even when the test process has elevated privileges.
    REQUIRE(fs::create_directory(path));
    if constexpr (std::is_same_v<Document, editor::TextDocument>)
        checkFailedReload();
    REQUIRE_FALSE(doc.save());
    CHECK_FALSE(doc.lastError().empty());
    CHECK(doc.isDirty());
    verify(doc);
    REQUIRE(fs::is_directory(path));
    REQUIRE(fs::remove(path));
    fs::rename(backup, path);

    REQUIRE_MESSAGE(doc.save(), doc.lastError());
    CHECK(doc.lastError().empty());
    CHECK_FALSE(doc.isDirty());
    if constexpr (requires { Document::createDefaultFile(path, message); })
    {
        const auto edited = savedBytes(path);
        message.clear();
        CHECK_FALSE(Document::createDefaultFile(path, message));
        CHECK_FALSE(message.empty());
        CHECK(savedBytes(path) == edited);
    }

    Document reopened;
    REQUIRE_MESSAGE(reopened.open(path), reopened.lastError());
    CHECK_FALSE(reopened.isDirty());
    verify(reopened);
}
}  // namespace

TEST_SUITE("Document save retry and exclusive creation")
{
    TEST_CASE("Text preserves edited bytes")
    {
        const std::string edited("new\0text", 8);
        checkSaveRetry<editor::TextDocument>("sample.txt", [&](auto& doc) { doc.content() = edited; },
                                             [&](auto& doc) { CHECK(doc.content() == edited); });
    }

    TEST_CASE("Animation preserves the loop setting")
    {
        bool loop = false;
        checkSaveRetry<editor::AniDocument>("sample.ani", [&](auto& doc) {
            loop = !doc.animation().loop;
            doc.animation().loop = loop;
        }, [&](auto& doc) { CHECK(doc.animation().loop == loop); });
    }

    TEST_CASE("Box preserves duration")
    {
        checkSaveRetry<editor::BoxDocument>("sample.box", [](auto& doc) { doc.data().duration = 1375; },
                                            [](auto& doc) { CHECK(doc.data().duration == 1375); });
    }

    TEST_CASE("Motion preserves the added entry")
    {
        checkSaveRetry<editor::MotionDocument>("sample.motion", [](auto& doc) {
            doc.data().motions.emplace_back().name = "edited";
        }, [](auto& doc) {
            REQUIRE(doc.data().motions.size() == 1);
            CHECK(doc.data().motions.front().name == "edited");
        });
    }

    TEST_CASE("Layer preserves the root name")
    {
        checkSaveRetry<editor::LayerDocument>("sample.layer", [](auto& doc) { doc.root().name = "edited"; },
                                              [](auto& doc) { CHECK(doc.root().name == "edited"); });
    }

    TEST_CASE("Behavior tree preserves the tree name")
    {
        checkSaveRetry<editor::BehaviorTreeDocument>("sample.btree", [](auto& doc) { doc.data().name = "edited"; },
                                                     [](auto& doc) { CHECK(doc.data().name == "edited"); });
    }
}
