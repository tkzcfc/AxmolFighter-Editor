#include "doctest/doctest.h"
#include "ui/widgets/PropertyEdit.h"

namespace editor
{
TEST_CASE("An idle property cancels only a transaction it prepared")
{
    const auto idle = decidePropertyEdit("", "name", true, {});
    CHECK_FALSE(idle.claim);
    CHECK_FALSE(idle.commit);
    CHECK(idle.cancel);

    const auto existing = decidePropertyEdit("", "name", false, {});
    CHECK_FALSE(existing.cancel);

    PropertyEditPhase active;
    active.active = true;
    const auto unclaimed = decidePropertyEdit("", "name", true, active);
    CHECK_FALSE(unclaimed.claim);
    CHECK(unclaimed.cancel);
}

TEST_CASE("A property holds its transaction across a drag until deactivation")
{
    PropertyEditPhase press;
    press.activated = true;
    press.active = true;
    const auto start = decidePropertyEdit("", "rotation", true, press);
    CHECK(start.claim);
    CHECK_FALSE(start.commit);
    CHECK_FALSE(start.cancel);

    PropertyEditPhase drag;
    drag.active = true;
    drag.changed = true;
    const auto update = decidePropertyEdit("rotation", "rotation", false, drag);
    CHECK_FALSE(update.claim);
    CHECK_FALSE(update.commit);
    CHECK_FALSE(update.cancel);
    CHECK(decidePropertyEdit("", "rotation", true, drag).claim);
    CHECK_FALSE(decidePropertyEdit("rotation", "rotation", false, {}).commit);

    PropertyEditPhase release;
    release.deactivated = true;
    CHECK(decidePropertyEdit("rotation", "rotation", false, release).commit);
    release.deactivatedAfterEdit = true;
    CHECK(decidePropertyEdit("rotation", "rotation", false, release).commit);
}

TEST_CASE("An inactive change claims and commits immediately without waiting for deactivation")
{
    PropertyEditPhase step;
    step.changed = true;
    const auto result = decidePropertyEdit("", "slice.left", true, step);
    CHECK(result.claim);
    CHECK(result.commit);
    CHECK_FALSE(result.cancel);

    const auto existing = decidePropertyEdit("", "slice.left", false, step);
    CHECK(existing.claim);
    CHECK(existing.commit);

    const auto owned = decidePropertyEdit("slice.left", "slice.left", false, step);
    CHECK_FALSE(owned.claim);
    CHECK(owned.commit);
}

TEST_CASE("A sibling field cannot take over or end the current property edit")
{
    PropertyEditPhase sibling;
    sibling.changed = true;
    sibling.activated = true;
    sibling.deactivated = true;
    const auto result = decidePropertyEdit("slice.left", "slice.right", false, sibling);
    CHECK_FALSE(result.claim);
    CHECK_FALSE(result.commit);
    CHECK_FALSE(result.cancel);
}
}  // namespace editor
