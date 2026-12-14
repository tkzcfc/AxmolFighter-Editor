#include "TestTempDirectory.h"
#include "combat/BoxEditorSessionService.h"
#include "core/ProjectSettings.h"
#include "documents/BoxDocument.h"
#include "doctest/doctest.h"

#include <filesystem>
#include <string>

TEST_SUITE("BoxEditorSessionService")
{
    TEST_CASE("bind tracks selection and playback by document path")
    {
        const editor::test::TestTempDirectory files;
        const auto path = files.file("first.box");
        std::string message;
        REQUIRE_MESSAGE(editor::BoxDocument::createDefaultFile(path, message), message);
        editor::BoxDocument first, next;
        REQUIRE_MESSAGE(first.open(path), first.lastError());
        auto& data = first.data();
        data.duration = 100;
        data.tracks = {{"body", "hitbox", {}}, {"strike", "attack", {{0, {}}, {60, {}}}}};
        data.events = {{0, "start", ""}, {60, "end", ""}};
        REQUIRE_MESSAGE(first.save(), first.lastError());

        const editor::ProjectSettings settings;
        editor::BoxEditorSessionService session;
        session.bind(first, settings);
        session.selectedTrack = 1;
        session.selectedKey = 1;
        session.selectedEvent = 1;
        session.setPlayheadMs(80);
        session.setPlaying(true);
        REQUIRE(session.isPlaying());

        SUBCASE("reopening the same path preserves valid state")
        {
            REQUIRE_MESSAGE(next.open(path), next.lastError());
            session.bind(next, settings);
            CHECK(session.document() == &next);
            CHECK(session.selectedTrack == 1);
            CHECK(session.selectedKey == 1);
            CHECK(session.selectedEvent == 1);
            CHECK(session.playheadMs() == 80);
            CHECK(session.isPlaying());
        }

        SUBCASE("shortening the file clears stale indices and clamps the playhead")
        {
            data.duration = 40;
            data.tracks[1].keys.resize(1);
            data.events.resize(1);
            REQUIRE_MESSAGE(first.save(), first.lastError());
            REQUIRE_MESSAGE(next.open(path), next.lastError());
            session.bind(next, settings);
            CHECK(session.selectedTrack == 1);
            CHECK(session.selectedKey == -1);
            CHECK(session.selectedEvent == -1);
            CHECK(session.playheadMs() == 39);
            CHECK(session.isPlaying());

            session.selectedKey = 0;
            next.data().tracks.resize(1);
            session.bind(next, settings);
            CHECK(session.selectedTrack == -1);
            CHECK(session.selectedKey == -1);
        }

        SUBCASE("switching paths resets state even with identical content")
        {
            namespace fs = std::filesystem;
            const auto other = files.file("second.box");
            REQUIRE(std::filesystem::copy_file(path, other));
            REQUIRE_MESSAGE(next.open(other), next.lastError());
            session.bind(next, settings);
            CHECK(session.document() == &next);
            CHECK(session.selectedTrack == -1);
            CHECK(session.selectedKey == -1);
            CHECK(session.selectedEvent == -1);
            CHECK(session.playheadMs() == 0);
            CHECK_FALSE(session.isPlaying());
        }
    }
}
