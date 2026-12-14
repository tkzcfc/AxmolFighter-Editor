#include "TestTempDirectory.h"
#include "doctest/doctest.h"
#include "documents/LayerDocument.h"

#include <string>

TEST_CASE("LayerDocument restores grouped edits and selection relative to the saved content")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("history.layer");
    editor::LayerDocument doc;
    std::string message;
    REQUIRE_MESSAGE(editor::LayerDocument::createDefaultFile(path, message), message);
    REQUIRE_MESSAGE(doc.open(path), doc.lastError());
    const auto rootName = doc.root().name;
    const auto* shape = doc.addShape("Circle");
    REQUIRE(shape != nullptr);
    const auto shapeId = shape->id;
    const auto radius = shape->radius;
    REQUIRE_MESSAGE(doc.save(), doc.lastError());
    CHECK_FALSE(doc.isDirty());

    REQUIRE(doc.selectNode(doc.root().id));
    CHECK(doc.selectedNode() == &doc.root());
    CHECK(doc.selectedShapeId().empty());
    CHECK_FALSE(doc.isDirty());
    doc.markDirty();
    CHECK_FALSE(doc.isDirty());

    REQUIRE(doc.selectShape(shapeId));
    CHECK(doc.selectedNodeId().empty());
    REQUIRE(doc.selectedShape() != nullptr);
    CHECK_FALSE(doc.isDirty());

    REQUIRE(doc.beginUndoTransaction());
    doc.selectedShape()->radius = radius + 10.0f;
    doc.markDirty();
    CHECK(doc.isDirty());
    REQUIRE(doc.selectNode(doc.root().id));
    doc.root().name = "Edited";
    doc.markDirty();
    doc.commitUndoTransaction();
    CHECK(doc.isDirty());

    REQUIRE(doc.undo());
    CHECK(doc.root().name == rootName);
    CHECK(doc.selectedNodeId().empty());
    CHECK(doc.selectedShapeId() == shapeId);
    REQUIRE(doc.selectedShape() != nullptr);
    CHECK(doc.selectedShape()->radius == radius);
    CHECK_FALSE(doc.isDirty());

    REQUIRE(doc.undo());
    CHECK(doc.shapes().empty());
    CHECK(doc.selectedNode() == &doc.root());
    CHECK(doc.isDirty());
    CHECK_FALSE(doc.canUndo());
}
