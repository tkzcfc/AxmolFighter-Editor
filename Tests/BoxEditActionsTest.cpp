#include "TestTempDirectory.h"
#include "features/combat/session/BoxEditorSessionService.h"
#include "core/ProjectSettings.h"
#include "documents/BoxDocument.h"
#include "framework/documents/DocumentRegistry.h"
#include "doctest/doctest.h"
#include "features/combat/session/BoxEditActions.h"

#include <memory>
#include <string>

TEST_SUITE("BoxEditActions")
{
    TEST_CASE("inspector and timeline edits share document history and session state")
    {
        const editor::test::TestTempDirectory files;
        const auto path = files.file("actions.box");
        std::string message;
        REQUIRE_MESSAGE(editor::BoxDocument::createDefaultFile(path, message), message);
        editor::DocumentRegistry registry;
        auto owned = std::make_unique<editor::BoxDocument>();
        REQUIRE_MESSAGE(owned->open(path), owned->lastError());
        auto& document = static_cast<editor::BoxDocument&>(*registry.openOrActivate(std::move(owned)));
        auto& data = document.data();
        const editor::CombatBox box{{1, 2, 3}, {4, 5, 6}};
        data.duration = 100;
        data.tracks = {{"strike", "attack", {{10, box}, {40, {}}, {80, {}}}}, {"body", "hitbox", {{40, {}}}}};
        data.events = {{25, "start", ""}};
        REQUIRE_MESSAGE(document.save(), document.lastError());
        // Reload so the undo checkpoint also starts at the saved fixture.
        REQUIRE_MESSAGE(document.open(path), document.lastError());

        const editor::ProjectSettings settings;
        editor::BoxEditorSessionService session;
        session.bind(registry, document, settings);
        editor::BoxEditActions actions(document, session);
        const auto revision = document.revision();

        SUBCASE("only key selection seeks before adding a key on another track")
        {
            CHECK_FALSE(actions.canAddKey());
            actions.selectKey(0, 2);
            CHECK(session.playheadMs() == 80);
            actions.selectEvent(0);
            CHECK(session.selectedEvent == 0);
            CHECK(session.selectedTrack == -1);
            CHECK(session.selectedKey == -1);
            actions.selectTrack(1);
            CHECK(session.selectedEvent == -1);
            CHECK(session.playheadMs() == 80);
            CHECK_FALSE(document.isDirty());
            CHECK(document.revision() == revision);

            REQUIRE(actions.canAddKey());
            actions.addKey();
            CHECK(session.selectedTrack == 1);
            CHECK(session.selectedKey == 1);
            REQUIRE(data.tracks[1].keys.size() == 2);
            CHECK(data.tracks[1].keys[1].timeMs == 80);
            CHECK(document.isDirty());
            CHECK(document.canUndo());
        }

        SUBCASE("one drag crosses a key and replaces another in a single undo step")
        {
            actions.selectKey(0, 0);
            auto moved = data.tracks[0].keys[0];
            REQUIRE(document.beginEditTransaction());
            moved.timeMs = 60;
            actions.moveKey(0, 0, moved);
            REQUIRE(session.selectedKey == 1);
            CHECK(session.playheadMs() == 60);
            CHECK(document.revision() > revision);
            moved.timeMs = 80;
            actions.moveKey(0, session.selectedKey, moved);
            CHECK_FALSE(document.canUndo());
            document.commitEditTransaction();

            REQUIRE(data.tracks[0].keys.size() == 2);
            CHECK(data.tracks[0].keys[0].timeMs == 40);
            CHECK(data.tracks[0].keys[1] == moved);
            CHECK(session.selectedTrack == 0);
            CHECK(session.selectedKey == 1);
            CHECK(session.playheadMs() == 80);
            CHECK(document.isDirty());
            REQUIRE(document.undo());
            CHECK_FALSE(document.isDirty());
            CHECK_FALSE(document.canUndo());
        }

        SUBCASE("shifting clamps the whole track and follows the selected middle key")
        {
            actions.selectKey(0, 1);
            const auto& keys = data.tracks[0].keys;
            actions.shiftKeys(200);
            REQUIRE(keys.size() == 3);
            CHECK(keys.front().timeMs == 29);
            CHECK(keys.back().timeMs == 99);
            CHECK(session.playheadMs() == 59);
            actions.shiftKeys(-200);
            CHECK(keys.front().timeMs == 0);
            CHECK(keys.back().timeMs == 70);
            CHECK(session.playheadMs() == 30);
            CHECK(data.tracks[1].keys.front().timeMs == 40);
        }

        SUBCASE("context paste targets another track and clearing keeps the selected key until deletion")
        {
            session.setKeyClipboard(data.tracks[0].keys[0]);
            actions.selectKey(0, 1);
            actions.pasteKey(1);
            const auto& keys = data.tracks[1].keys;
            REQUIRE(keys.size() == 1);
            CHECK(keys[0].box == box);
            CHECK(keys[0].timeMs == 40);
            CHECK(session.keyClipboard().timeMs == 10);
            CHECK(session.selectedTrack == 1);
            CHECK(session.selectedKey == 0);
            CHECK(document.canUndo());
            actions.clearKey(1, 0);
            REQUIRE(keys.size() == 1);
            CHECK_FALSE(keys[0].box.has_value());
            CHECK(session.selectedKey == 0);
            actions.createKeyBox(1, 0);
            CHECK(keys[0].box.has_value());
            actions.deleteKey(1, 0);
            CHECK(keys.empty());
            CHECK(session.selectedTrack == 1);
            CHECK(session.selectedKey == -1);
            CHECK(session.playheadMs() == 40);
        }

        SUBCASE("duplicate inserts beside the source and paste replaces the new track within duration")
        {
            actions.selectKey(0, 1);
            session.setTrackClipboard(data.tracks[0]);
            actions.duplicateTrack();
            REQUIRE(data.tracks.size() == 3);
            CHECK(session.selectedTrack == 1);
            CHECK(session.selectedKey == 1);
            CHECK(data.tracks[1].name == "strike Copy");
            CHECK(data.tracks[1].keys == data.tracks[0].keys);
            actions.addTrack();
            REQUIRE(session.selectedTrack == 3);
            CHECK(session.selectedKey == -1);
            actions.setDuration(80);
            actions.pasteTrack();
            REQUIRE(data.tracks.size() == 4);
            CHECK(data.tracks[3] == data.tracks[1]);
            CHECK(data.tracks[3].keys.size() == 2);
            CHECK(session.trackClipboard().keys.size() == 3);
        }

        SUBCASE("events can reach the duration while keys stop one millisecond earlier")
        {
            actions.selectKey(0, 2);
            actions.addEvent();
            REQUIRE(data.events.size() == 2);
            CHECK(data.events[1].timeMs == 80);
            CHECK(session.selectedEvent == 1);
            CHECK(session.selectedKey == 2);
            actions.setEventTime(150);
            CHECK(data.events[1].timeMs == 100);
            CHECK(session.playheadMs() == 80);
            actions.selectKey(0, 2);
            CHECK(session.selectedEvent == -1);
            actions.moveKey(0, 2, {150, {}});
            CHECK(data.tracks[0].keys.back().timeMs == 99);
            CHECK(session.playheadMs() == 99);
        }

        SUBCASE("zero duration removes keys and leaves seeking to the caller")
        {
            actions.selectTrack(0);
            session.setPlayheadMs(60);
            actions.setDuration(-1);
            CHECK(data.duration == 0);
            CHECK(data.tracks[0].keys.empty());
            CHECK(data.tracks[1].keys.empty());
            REQUIRE(data.events.size() == 1);
            CHECK(data.events[0].timeMs == 0);
            CHECK_FALSE(actions.canAddKey());
            CHECK(document.isDirty());
            CHECK(document.canUndo());
            CHECK(session.playheadMs() == 60);
            session.setPlayheadMs(session.playheadMs());
            CHECK(session.playheadMs() == 0);
        }
    }
}
