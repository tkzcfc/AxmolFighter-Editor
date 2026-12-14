#include "TestTempDirectory.h"
#include "doctest/doctest.h"
#include "documents/AniDocument.h"
#include "documents/LayerDocument.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>

namespace
{
std::string readDocumentBytes(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    REQUIRE(input.is_open());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

template <class Document, class Invalidate, class Repair, class Verify>
void checkInvalidSave(const std::filesystem::path& name, Invalidate invalidate, Repair repair, Verify verify)
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file(name);
    std::string message;
    REQUIRE_MESSAGE(Document::createDefaultFile(path, message), message);
    const auto original = readDocumentBytes(path);

    Document doc;
    REQUIRE_MESSAGE(doc.open(path), doc.lastError());
    REQUIRE_FALSE(doc.isDirty());
    invalidate(doc);
    REQUIRE(doc.isDirty());
    const bool canUndoBeforeSave = doc.canUndo();
    REQUIRE_FALSE(doc.save());
    CHECK_FALSE(doc.lastError().empty());
    CHECK(doc.isDirty());
    CHECK(doc.canUndo() == canUndoBeforeSave);
    CHECK(readDocumentBytes(path) == original);

    repair(doc);
    doc.markDirty();
    REQUIRE_MESSAGE(doc.save(), doc.lastError());
    CHECK(doc.lastError().empty());
    CHECK_FALSE(doc.isDirty());

    Document reopened;
    REQUIRE_MESSAGE(reopened.open(path), reopened.lastError());
    CHECK_FALSE(reopened.isDirty());
    verify(reopened);
}
}  // namespace

TEST_CASE("AniDocument rejects an empty Template path and saves the repaired frame")
{
    checkInvalidSave<editor::AniDocument>(
        "invalid.ani",
        [](auto& doc) {
            auto& frame = doc.animation().frames.emplace_back();
            frame.sourceType = editor::AnimationFrameSourceType::Template;
            frame.templatePath.clear();
            doc.markDirty();
        },
        [](auto& doc) {
            REQUIRE(doc.animation().frames.size() == 1);
            auto& frame = doc.animation().frames.front();
            CHECK(frame.sourceType == editor::AnimationFrameSourceType::Template);
            CHECK(frame.templatePath.empty());
            frame.templatePath = "images/idle.png";
        },
        [](const auto& doc) {
            REQUIRE(doc.animation().frames.size() == 1);
            const auto& frame = doc.animation().frames.front();
            CHECK(frame.sourceType == editor::AnimationFrameSourceType::Template);
            CHECK(frame.templatePath == "images/idle.png");
        });
}

TEST_CASE("LayerDocument rejects an infinite Float shape property and saves the repaired value")
{
    checkInvalidSave<editor::LayerDocument>(
        "invalid.layer",
        [](auto& doc) {
            // addShape marks the scene dirty before the invalid value can enter an undo snapshot.
            auto& property = doc.addShape("Circle")->properties.emplace_back();
            property.key = "weight";
            property.type = "Float";
            property.floatValue = std::numeric_limits<float>::infinity();
            REQUIRE(doc.canUndo());
        },
        [](auto& doc) {
            REQUIRE(doc.shapes().size() == 1);
            REQUIRE(doc.shapes().front().properties.size() == 1);
            auto& property = doc.shapes().front().properties.front();
            CHECK(property.floatValue == std::numeric_limits<float>::infinity());
            property.floatValue = 2.5f;
        },
        [](const auto& doc) {
            REQUIRE(doc.shapes().size() == 1);
            REQUIRE(doc.shapes().front().properties.size() == 1);
            const auto& property = doc.shapes().front().properties.front();
            CHECK(property.key == "weight");
            CHECK(property.type == "Float");
            CHECK(property.floatValue == 2.5f);
        });
}
