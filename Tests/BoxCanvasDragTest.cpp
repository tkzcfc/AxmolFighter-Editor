#include "doctest/doctest.h"

#include "TestTempDirectory.h"
#include "documents/BoxDocument.h"
#include "framework/documents/DocumentRegistry.h"
#include "features/combat/session/BoxCanvasDrag.h"

#include <memory>
#include <string>

namespace editor
{
TEST_CASE("Box canvas drag edits the original key in one transaction")
{
    DocumentRegistry registry;
    auto* document = static_cast<BoxDocument*>(registry.openOrActivate(std::make_unique<BoxDocument>()));
    REQUIRE(document);
    const CombatBox original{{10, 20, 30}, {8, 9, 12}};
    document->data().tracks.emplace_back().keys.push_back({0, original});
    const auto box = [&]() { return document->data().tracks.at(0).keys.at(0).box.value(); };
    BoxCanvasDrag drag;

    SUBCASE("movement rounds the total displacement from the starting point")
    {
        drag.begin(*document, 0, 0, 5.25f, -3.25f, false, false, false, false);
        REQUIRE(drag.active());
        drag.update(registry, *document, 9.5f, 1.5f);
        CHECK((box().pos == Vec3i{14, 20, 35}));
        drag.update(registry, *document, 6.75f, -5.75f);
        const CombatBox moved{{12, 20, 27}, original.size};
        CHECK(box() == moved);
        CHECK_FALSE(document->canUndo());
        drag.finish(registry, *document);
        CHECK_FALSE(drag.active());
        REQUIRE(document->undo());
        CHECK(box() == original);
        CHECK_FALSE(document->canUndo());
        REQUIRE(document->redo());
        CHECK(box() == moved);
    }

    SUBCASE("a single edge ignores motion along the other axis")
    {
        drag.begin(*document, 0, 0, 0, 0, false, false, false, true);
        drag.update(registry, *document, 7, -3);
        CHECK((box() == CombatBox{{10, 20, 27}, {8, 9, 15}}));
        drag.finish(registry, *document);
    }

    SUBCASE("corner resize clamps sizes while the negative edge follows the pointer")
    {
        drag.begin(*document, 0, 0, 0, 0, false, true, true, false);
        drag.update(registry, *document, 10, -15);
        CHECK((box() == CombatBox{{20, 20, 30}, {1, 9, 1}}));
        drag.update(registry, *document, 2, 4);
        CHECK((box() == CombatBox{{12, 20, 30}, {6, 9, 16}}));
        drag.finish(registry, *document);
    }

    SUBCASE("positive edges win overlapping hits on both axes")
    {
        drag.begin(*document, 0, 0, 0, 0, true, true, true, true);
        drag.update(registry, *document, 3, -2);
        CHECK((box() == CombatBox{original.pos, {11, 9, 10}}));
        drag.finish(registry, *document);
    }

    SUBCASE("invalid targets are ignored and cancellation resolves the transaction")
    {
        drag.begin(*document, -1, 0, 0, 0, false, false, false, false);
        drag.begin(*document, 0, 1, 0, 0, false, false, false, false);
        CHECK_FALSE(drag.active());
        drag.begin(*document, 0, 0, 0, 0, false, false, false, false);
        document->data().tracks.clear();
        const auto revision = document->revision();
        drag.update(registry, *document, 1, 2);
        CHECK(document->revision() == revision + 1);
        CHECK_FALSE(drag.active());
        CHECK(document->beginEditTransaction());
        document->cancelEditTransaction();
        CHECK(box() == original);
    }

    SUBCASE("switching documents cancels the original owner without touching the new document")
    {
        drag.begin(*document, 0, 0, 0, 0, false, false, false, false);
        drag.update(registry, *document, 5, 7);
        CHECK((box().pos == Vec3i{15, 20, 37}));
        auto& other = static_cast<BoxDocument&>(*registry.openOrActivate(std::make_unique<BoxDocument>()));
        REQUIRE(other.documentId() != document->documentId());
        other.data().tracks.emplace_back().keys.push_back({0, CombatBox{{1, 2, 3}, {4, 5, 6}}});
        const auto otherBox = other.data().tracks[0].keys[0].box.value();
        REQUIRE(other.beginEditTransaction());
        SUBCASE("motion after switch") { drag.update(registry, other, 100, 100); }
        SUBCASE("release after switch") { drag.finish(registry, other); }
        CHECK_FALSE(drag.active());
        CHECK(box() == original);
        CHECK(other.data().tracks[0].keys[0].box.value() == otherBox);
        CHECK_FALSE(other.beginEditTransaction());
        other.cancelEditTransaction();
        REQUIRE(document->beginEditTransaction());
        drag.cancel(registry);
        CHECK_FALSE(document->beginEditTransaction());
        document->cancelEditTransaction();
    }

    SUBCASE("closing the owner discards the drag without resolving a replacement transaction")
    {
        drag.begin(*document, 0, 0, 0, 0, false, false, false, false);
        REQUIRE(drag.active());
        std::string message;
        REQUIRE(registry.closeDocument(0, message, true));
        auto& replacement = static_cast<BoxDocument&>(*registry.openOrActivate(std::make_unique<BoxDocument>()));
        REQUIRE(replacement.beginEditTransaction());
        drag.finish(registry, replacement);
        CHECK_FALSE(drag.active());
        CHECK_FALSE(replacement.beginEditTransaction());
        replacement.cancelEditTransaction();
    }

    SUBCASE("undo during motion invalidates the drag even with the same owner")
    {
        drag.begin(*document, 0, 0, 0, 0, false, false, false, false);
        drag.update(registry, *document, 5, 7);
        CHECK_FALSE(document->undo());
        drag.update(registry, *document, 8, 9);
        CHECK_FALSE(drag.active());
        CHECK(box() == original);
        CHECK_FALSE(document->canUndo());
    }

    SUBCASE("a busy document retains its transaction")
    {
        REQUIRE(document->beginEditTransaction());
        drag.begin(*document, 0, 0, 0, 0, false, false, false, false);
        CHECK_FALSE(drag.active());
        drag.cancel(registry);
        CHECK_FALSE(document->beginEditTransaction());
        document->cancelEditTransaction();
    }
}

TEST_CASE("Box canvas drag reload invalidates its transaction and later edits remain undoable")
{
    const test::TestTempDirectory files;
    const auto path = files.file("reload-mid-drag.box");
    std::string message;
    REQUIRE_MESSAGE(BoxDocument::createDefaultFile(path, message), message);

    auto owned = std::make_unique<BoxDocument>();
    REQUIRE_MESSAGE(owned->open(path), owned->lastError());
    const CombatBox initial{{10, 20, 30}, {8, 9, 12}};
    owned->data().tracks = {{"strike", "attack", {{0, initial}}}};
    REQUIRE_MESSAGE(owned->save(), owned->lastError());
    REQUIRE_MESSAGE(owned->open(path), owned->lastError());

    DocumentRegistry registry;
    auto* document = static_cast<BoxDocument*>(registry.openOrActivate(std::move(owned)));
    REQUIRE(document);
    const DocumentId id = document->documentId();
    const auto generation = document->loadGeneration();
    BoxCanvasDrag drag;
    drag.begin(*document, 0, 0, 0, 0, false, false, false, false);
    REQUIRE(drag.active());
    drag.update(registry, *document, 7, 9);
    CHECK((document->data().tracks[0].keys[0].box->pos == Vec3i{17, 20, 39}));

    CHECK_FALSE(document->open(files.file("missing.box")));
    CHECK(document->loadGeneration() == generation);
    REQUIRE_MESSAGE(document->open(path), document->lastError());
    CHECK(document->loadGeneration() == generation + 1);
    CHECK(document->documentId() == id);
    CHECK((document->data().tracks[0].keys[0].box->pos == initial.pos));
    REQUIRE(document->beginEditTransaction());
    SUBCASE("stale motion") { drag.update(registry, *document, 50, 50); }
    SUBCASE("stale release") { drag.finish(registry, *document); }
    SUBCASE("stale cancellation") { drag.cancel(registry); }
    CHECK_FALSE(drag.active());
    CHECK((document->data().tracks[0].keys[0].box->pos == initial.pos));
    CHECK_FALSE(document->canUndo());
    CHECK_FALSE(document->beginEditTransaction());
    document->cancelEditTransaction();

    drag.begin(*document, 0, 0, 0, 0, false, false, false, false);
    REQUIRE(drag.active());
    drag.update(registry, *document, 3, -4);
    const CombatBox edited{{13, 20, 26}, initial.size};
    CHECK(document->data().tracks[0].keys[0].box.value() == edited);
    drag.finish(registry, *document);
    CHECK_FALSE(drag.active());
    REQUIRE(document->undo());
    CHECK(document->data().tracks[0].keys[0].box.value() == initial);
    CHECK(document->loadGeneration() == generation + 1);
}
}  // namespace editor
