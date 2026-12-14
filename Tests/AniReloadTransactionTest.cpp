#include "TestTempDirectory.h"
#include "documents/AniDocument.h"
#include "doctest/doctest.h"

TEST_CASE("ANI reload discards a pending transaction before starting a new undo history")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("reload.ani");
    std::string message;
    REQUIRE_MESSAGE(editor::AniDocument::createDefaultFile(path, message), message);
    editor::AniDocument document;
    REQUIRE_MESSAGE(document.open(path), document.lastError());
    document.animation().frames.emplace_back().path = "saved.png";
    REQUIRE_MESSAGE(document.save(), document.lastError());
    document.animation().frames.front().offset.x = 10.0f;
    document.markDirty();
    REQUIRE(document.beginEditTransaction());
    document.animation().frames.front().offset.x = 20.0f;
    document.markDirty();

    SUBCASE("failed open keeps the original transaction")
    {
        CHECK_FALSE(document.open(files.file("missing.ani")));
        document.cancelEditTransaction();
        CHECK(document.animation().frames.front().offset.x == 10.0f);
        return;
    }
    SUBCASE("stale cancellation")
    {
        REQUIRE_MESSAGE(document.open(path), document.lastError());
        document.cancelEditTransaction();
    }
    SUBCASE("stale commit")
    {
        REQUIRE_MESSAGE(document.open(path), document.lastError());
        document.commitEditTransaction();
    }
    REQUIRE(document.animation().frames.size() == 1);
    CHECK(document.animation().frames.front().offset.x == 0.0f);
    CHECK_FALSE(document.isDirty());
    CHECK_FALSE(document.canUndo());
    CHECK_FALSE(document.canRedo());
    REQUIRE(document.beginEditTransaction());
    document.animation().frames.front().offset.x = 30.0f;
    document.markDirty();
    document.commitEditTransaction();
    REQUIRE(document.undo());
    CHECK(document.animation().frames.front().offset.x == 0.0f);
    CHECK_FALSE(document.isDirty());
    CHECK_FALSE(document.canUndo());
}
