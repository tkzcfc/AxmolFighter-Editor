#include "doctest/doctest.h"

#include "documents/BoxDocument.h"
#include "features/combat/session/BoxCanvasDrag.h"

namespace editor
{
TEST_CASE("Box canvas drag edits the original key in one transaction")
{
    BoxDocument document;
    const CombatBox original{{10, 20, 30}, {8, 9, 12}};
    document.data().tracks.emplace_back().keys.push_back({0, original});
    const auto box = [&]() { return document.data().tracks.at(0).keys.at(0).box.value(); };
    BoxCanvasDrag drag;

    SUBCASE("movement rounds the total displacement from the starting point")
    {
        drag.begin(document, 0, 0, 5.25f, -3.25f, false, false, false, false);
        REQUIRE(drag.active());
        drag.update(document, 9.5f, 1.5f);
        CHECK((box().pos == Vec3i{14, 20, 35}));
        drag.update(document, 6.75f, -5.75f);
        const CombatBox moved{{12, 20, 27}, original.size};
        CHECK(box() == moved);
        CHECK_FALSE(document.canUndo());
        drag.finish(document);
        CHECK_FALSE(drag.active());
        REQUIRE(document.undo());
        CHECK(box() == original);
        CHECK_FALSE(document.canUndo());
        REQUIRE(document.redo());
        CHECK(box() == moved);
    }

    SUBCASE("a single edge ignores motion along the other axis")
    {
        drag.begin(document, 0, 0, 0, 0, false, false, false, true);
        drag.update(document, 7, -3);
        CHECK((box() == CombatBox{{10, 20, 27}, {8, 9, 15}}));
        drag.finish(document);
    }

    SUBCASE("corner resize clamps sizes while the negative edge follows the pointer")
    {
        drag.begin(document, 0, 0, 0, 0, false, true, true, false);
        drag.update(document, 10, -15);
        CHECK((box() == CombatBox{{20, 20, 30}, {1, 9, 1}}));
        drag.update(document, 2, 4);
        CHECK((box() == CombatBox{{12, 20, 30}, {6, 9, 16}}));
        drag.finish(document);
    }

    SUBCASE("positive edges win overlapping hits on both axes")
    {
        drag.begin(document, 0, 0, 0, 0, true, true, true, true);
        drag.update(document, 3, -2);
        CHECK((box() == CombatBox{original.pos, {11, 9, 10}}));
        drag.finish(document);
    }

    SUBCASE("invalid targets are ignored and reset leaves the transaction open")
    {
        drag.begin(document, -1, 0, 0, 0, false, false, false, false);
        drag.begin(document, 0, 1, 0, 0, false, false, false, false);
        CHECK_FALSE(drag.active());
        drag.begin(document, 0, 0, 0, 0, false, false, false, false);
        document.data().tracks.clear();
        const auto revision = document.revision();
        drag.update(document, 1, 2);
        CHECK(document.revision() == revision);
        drag.reset();
        CHECK_FALSE(drag.active());
        CHECK_FALSE(document.beginEditTransaction());
        document.cancelEditTransaction();
        CHECK(box() == original);
    }
}
}  // namespace editor
