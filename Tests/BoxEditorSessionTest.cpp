#include "TestTempDirectory.h"
#include "features/combat/session/BoxEditorSessionService.h"
#include "core/EditorContext.h"
#include "core/ProjectSettings.h"
#include "document_editors/BoxDocumentEditor.h"
#include "documents/BoxDocument.h"
#include "framework/documents/DocumentRegistry.h"
#include "doctest/doctest.h"

#include <filesystem>
#include <memory>
#include <string>

TEST_SUITE("BoxEditorSessionService")
{
    TEST_CASE("closing an inactive Box removes only its session and keeps both clipboards")
    {
        editor::EditorContext context;
        editor::BoxDocumentEditor sharedEditor;
        auto session = std::make_shared<editor::BoxEditorSessionService>();
        context.services().add(session);
        auto& registry = context.documents();
        auto* first = registry.openOrActivate(std::make_unique<editor::BoxDocument>());
        const auto firstId = first->documentId();
        sharedEditor.update(context, *first, 0.0f);
        session->setPlayheadMs(51);
        auto* second = registry.openOrActivate(std::make_unique<editor::BoxDocument>());
        const auto secondId = second->documentId();
        sharedEditor.update(context, *second, 0.0f);
        session->setPlayheadMs(72);
        auto* third = registry.openOrActivate(std::make_unique<editor::BoxDocument>());
        sharedEditor.update(context, *third, 0.0f);
        session->setPlayheadMs(93);
        const editor::BoxTrack track{"shared", "attack", {{13, editor::CombatBox{}}}};
        session->setTrackClipboard(track);
        session->setKeyClipboard(track.keys.front());
        REQUIRE(session->hasSession(firstId));
        std::string message;
        REQUIRE(registry.closeDocument(0, message));
        sharedEditor.onDocumentClosed(context, firstId);
        CHECK_FALSE(session->hasSession(firstId));
        CHECK(session->hasSession(secondId));
        CHECK(session->document() == third);
        CHECK(session->playheadMs() == 93);
        REQUIRE(registry.setActiveIndex(0));
        sharedEditor.update(context, *second, 0.0f);
        CHECK(session->playheadMs() == 72);
        CHECK(session->hasTrackClipboard());
        CHECK(session->trackClipboard() == track);
        CHECK(session->hasKeyClipboard());
        CHECK(session->keyClipboard() == track.keys.front());
    }

    TEST_CASE("session state follows registered document identity")
    {
        const editor::test::TestTempDirectory files;
        const auto path = files.file("first.box");
        std::string message;
        REQUIRE_MESSAGE(editor::BoxDocument::createDefaultFile(path, message), message);

        auto firstOwned = std::make_unique<editor::BoxDocument>();
        REQUIRE_MESSAGE(firstOwned->open(path), firstOwned->lastError());
        auto& data = firstOwned->data();
        data.duration = 100;
        data.tracks = {{"body", "hitbox", {}}, {"strike", "attack", {{0, {}}, {60, {}}}}};
        data.events = {{0, "start", ""}, {60, "end", ""}};
        REQUIRE_MESSAGE(firstOwned->save(), firstOwned->lastError());

        editor::DocumentRegistry registry;
        auto* first = static_cast<editor::BoxDocument*>(registry.openOrActivate(std::move(firstOwned)));
        REQUIRE(first);
        const editor::DocumentId firstId = first->documentId();
        REQUIRE(static_cast<bool>(firstId));

        const editor::ProjectSettings settings;
        editor::BoxEditorSessionService session;
        session.bind(registry, *first, settings);
        session.selectedTrack = 1;
        session.selectedKey = 1;
        session.selectedEvent = 1;
        session.setPlayheadMs(80);
        session.setPlaying(true);
        REQUIRE(session.isPlaying());

        SUBCASE("reloading the same registered instance preserves its session")
        {
            REQUIRE_MESSAGE(first->open(path), first->lastError());
            CHECK(first->documentId() == firstId);
            session.bind(registry, *first, settings);
            CHECK(session.document() == first);
            CHECK(session.selectedTrack == 1);
            CHECK(session.selectedKey == 1);
            CHECK(session.selectedEvent == 1);
            CHECK(session.playheadMs() == 80);
            CHECK(session.isPlaying());
        }

        SUBCASE("reload validation clamps stale selection and playhead state")
        {
            first->data().duration = 40;
            first->data().tracks[1].keys.resize(1);
            first->data().events.resize(1);
            REQUIRE_MESSAGE(first->save(), first->lastError());
            REQUIRE_MESSAGE(first->open(path), first->lastError());
            session.bind(registry, *first, settings);
            CHECK(session.selectedTrack == 1);
            CHECK(session.selectedKey == -1);
            CHECK(session.selectedEvent == -1);
            CHECK(session.playheadMs() == 39);
            CHECK(session.isPlaying());

            session.selectedKey = 0;
            first->data().tracks.resize(1);
            session.bind(registry, *first, settings);
            CHECK(session.selectedTrack == -1);
            CHECK(session.selectedKey == -1);
        }

        SUBCASE("switching documents restores independent state even for equal content")
        {
            const auto other = files.file("second.box");
            REQUIRE(std::filesystem::copy_file(path, other));
            auto nextOwned = std::make_unique<editor::BoxDocument>();
            REQUIRE_MESSAGE(nextOwned->open(other), nextOwned->lastError());
            auto* next = static_cast<editor::BoxDocument*>(registry.openOrActivate(std::move(nextOwned)));
            REQUIRE(next);
            CHECK(next->documentId() != firstId);

            session.setTrackClipboard(data.tracks[1]);
            session.setKeyClipboard(data.tracks[1].keys[1]);
            session.shiftKeysMs = 17;
            session.clear();
            CHECK(session.document() == nullptr);
            session.bind(registry, *next, settings);
            CHECK(session.shiftKeysMs == 0);
            CHECK(session.hasTrackClipboard());
            CHECK(session.hasKeyClipboard());
            CHECK(session.trackClipboard() == data.tracks[1]);
            CHECK(session.keyClipboard() == data.tracks[1].keys[1]);
            CHECK(session.document() == next);
            CHECK(session.selectedTrack == -1);
            CHECK(session.selectedKey == -1);
            CHECK(session.selectedEvent == -1);
            CHECK(session.playheadMs() == 0);
            CHECK_FALSE(session.isPlaying());

            const editor::BoxTrack sharedTrack{"shared", "attack", {{0, editor::CombatBox{}}}};
            const editor::BoxKey sharedKey{13, editor::CombatBox{}};
            session.setTrackClipboard(sharedTrack);
            session.setKeyClipboard(sharedKey);
            session.selectedTrack = 0;
            session.shiftKeysMs = 23;
            session.setPlayheadMs(25);
            session.bind(registry, *first, settings);
            CHECK(session.shiftKeysMs == 17);
            CHECK(session.selectedTrack == 1);
            CHECK(session.selectedKey == 1);
            CHECK(session.selectedEvent == 1);
            CHECK(session.playheadMs() == 80);
            CHECK(session.isPlaying());

            session.bind(registry, *next, settings);
            CHECK(session.selectedTrack == 0);
            CHECK(session.playheadMs() == 25);
            CHECK(session.shiftKeysMs == 23);
            CHECK_FALSE(session.isPlaying());
            CHECK(session.hasTrackClipboard());
            CHECK(session.hasKeyClipboard());
            CHECK(session.trackClipboard() == sharedTrack);
            CHECK(session.keyClipboard() == sharedKey);
        }

        SUBCASE("closing and reopening the same path starts a fresh session")
        {
            session.bind(registry, *first, settings);
            std::string closeMessage;
            REQUIRE_MESSAGE(registry.closeDocument(0, closeMessage), closeMessage);
            CHECK(session.document() == nullptr);
            session.clear();
            CHECK(session.selectedTrack == -1);
            CHECK(session.playheadMs() == 0);

            auto reopenedOwned = std::make_unique<editor::BoxDocument>();
            REQUIRE_MESSAGE(reopenedOwned->open(path), reopenedOwned->lastError());
            auto* reopened = static_cast<editor::BoxDocument*>(registry.openOrActivate(std::move(reopenedOwned)));
            REQUIRE(reopened);
            CHECK(reopened->documentId() != firstId);

            session.bind(registry, *reopened, settings);
            CHECK(session.document() == reopened);
            CHECK(session.selectedTrack == -1);
            CHECK(session.selectedKey == -1);
            CHECK(session.selectedEvent == -1);
            CHECK(session.playheadMs() == 0);
            CHECK_FALSE(session.isPlaying());
        }
    }
}
