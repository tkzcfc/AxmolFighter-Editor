#include "TestTempDirectory.h"
#include "doctest/doctest.h"
#include "documents/LayerDocument.h"

#include <fstream>

TEST_CASE("LayerDocument applies media creation sizes only to new children")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("defaults.layer");
    std::ofstream(path) << R"({"root":{"children":[{"type":"Label"},{"type":"Spine"},{"type":"FrameAnimation"}]}})";
    editor::LayerDocument layer;
    REQUIRE_MESSAGE(layer.open(path), layer.lastError());
    const auto& children = layer.root().children;
    REQUIRE(children.size() == 3);
    for (const auto& child : children)
    {
        CHECK(child.name == "Node");
        CHECK(child.size == editor::SceneSize{});
    }
    REQUIRE(layer.addChildOfType(layer.root().id, "Label") != nullptr);
    REQUIRE(layer.addChildOfType(layer.root().id, "Spine") != nullptr);
    REQUIRE(layer.addChildOfType(layer.root().id, "FrameAnimation") != nullptr);
    REQUIRE(children.size() == 6);
    CHECK((children[3].size == editor::SceneSize{180, 48}));
    CHECK((children[4].size == editor::SceneSize{160, 160}));
    CHECK((children[5].size == editor::SceneSize{100, 100}));
    for (int first : {0, 3})
    {
        CHECK(children[first].type == "Label");
        const auto& label = children[first].label;
        CHECK(label.text == "Label");
        CHECK(label.fontType == "System");
        CHECK(label.fontName == "Arial");
        CHECK(label.fontSize == 24);
        CHECK_FALSE(label.outlineEnabled);
        CHECK(children[first + 1].type == "Spine");
        const auto& spine = children[first + 1].spine;
        CHECK(spine.loop);
        CHECK(spine.timeScale == 1);
        CHECK_FALSE(spine.autoSize);
        CHECK(children[first + 2].type == "FrameAnimation");
        const auto& frame = children[first + 2].frameAnimation;
        CHECK(frame.playing);
        CHECK(frame.loop);
        CHECK(frame.previewVars.empty());
    }
}

TEST_CASE("LayerDocument preserves media fields and filters unsupported values on load")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("media.layer");
    std::ofstream(path) << R"({"root":{"children":[
        {"type":"Label","label":{"text":"Score","fontType":"TTF","fontName":"Display","fontPath":"score.ttf",
          "fontSize":32,"autoSizeMode":"Height","horizontalAlignment":"Left","verticalAlignment":"Top",
          "color":{"r":1,"g":0.5,"b":1,"a":1},"outlineEnabled":true,"outlineSize":3,
          "outlineColor":{"r":1,"g":1,"b":0.25,"a":1},"shadowEnabled":true,"shadowOffsetX":-3,
          "shadowOffsetY":4,"shadowColor":{"r":0.75,"g":0,"b":0,"a":1}}},
        {"type":"Label","label":{"fontType":"BMFont","fontPath":"digits.fnt","outlineEnabled":true}},
        {"type":"Spine","spine":{"jsonPath":"actor.json","atlasPath":"actor.atlas","animationName":"walk",
          "skinName":"winter","loop":false,"timeScale":0.5,"debugBones":true,"debugSlots":true,
          "debugMeshes":true,"autoSize":true}},
        {"type":"FrameAnimation","frameAnimation":{"aniPath":"spark.ani","blendSrc":"SRC_ALPHA","blendDst":"ONE",
          "playing":false,"loop":false,"previewVars":{"tone":"blue","suffix":"","":"bad","a{":"bad","b}":"bad","n":3}}}
    ]}})";
    const auto checkMedia = [](const editor::LayerDocument& layer) {
        const auto& nodes = layer.root().children;
        REQUIRE(nodes.size() == 4);
        const auto& label = nodes[0].label;
        CHECK(label.text == "Score");
        CHECK(label.fontType == "TTF");
        CHECK(label.fontName == "Display");
        CHECK(label.fontPath == "score.ttf");
        CHECK(label.fontSize == 32);
        CHECK(label.autoSizeMode == "Height");
        CHECK(label.horizontalAlignment == "Left");
        CHECK(label.verticalAlignment == "Top");
        CHECK(label.color.g == 0.5f);
        CHECK(label.outlineEnabled);
        CHECK(label.outlineSize == 3);
        CHECK(label.outlineColor.b == 0.25f);
        CHECK(label.shadowEnabled);
        CHECK((label.shadowOffset == editor::SceneVec2{-3, 4}));
        CHECK(label.shadowColor.r == 0.75f);
        CHECK(nodes[1].label.fontType == "BMFont");
        CHECK(nodes[1].label.fontPath == "digits.fnt");
        CHECK_FALSE(nodes[1].label.outlineEnabled);

        const auto& spine = nodes[2].spine;
        CHECK(spine.jsonPath == "actor.json");
        CHECK(spine.atlasPath == "actor.atlas");
        CHECK(spine.animationName == "walk");
        CHECK(spine.skinName == "winter");
        CHECK_FALSE(spine.loop);
        CHECK(spine.timeScale == 0.5f);
        CHECK(spine.debugBones);
        CHECK(spine.debugSlots);
        CHECK(spine.debugMeshes);
        CHECK(spine.autoSize);

        const auto& frame = nodes[3].frameAnimation;
        CHECK(frame.aniPath == "spark.ani");
        CHECK(frame.blendSrc == "SRC_ALPHA");
        CHECK(frame.blendDst == "ONE");
        CHECK_FALSE(frame.playing);
        CHECK_FALSE(frame.loop);
        CHECK(frame.previewVars.size() == 2);
        CHECK(frame.previewVars.at("tone") == "blue");
        CHECK(frame.previewVars.at("suffix").empty());
    };
    editor::LayerDocument layer;
    REQUIRE_MESSAGE(layer.open(path), layer.lastError());
    checkMedia(layer);
    REQUIRE_MESSAGE(layer.save(), layer.lastError());
    editor::LayerDocument reopened;
    REQUIRE_MESSAGE(reopened.open(path), reopened.lastError());
    checkMedia(reopened);
}

TEST_CASE("LayerDocument keeps nested preview variable undo snapshots independent of the saved checkpoint")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("variables.layer");
    std::ofstream(path) << R"({"root":{"children":[{"children":[{"id":"clip","type":"FrameAnimation",
        "frameAnimation":{"previewVars":{"tone":"blue"}}}]}]}})";
    editor::LayerDocument layer;
    REQUIRE_MESSAGE(layer.open(path), layer.lastError());
    REQUIRE(layer.selectNode("clip"));
    const auto tone = [&]() -> std::string& {
        REQUIRE(layer.selectedNode() != nullptr);
        return layer.selectedNode()->frameAnimation.previewVars.at("tone");
    };
    REQUIRE(layer.beginUndoTransaction());
    tone() = "red";
    layer.markDirty();
    CHECK(layer.isDirty());
    layer.cancelUndoTransaction();
    CHECK(tone() == "red");
    CHECK_FALSE(layer.canUndo());
    CHECK(layer.isDirty());

    tone() = "blue";
    layer.markDirty();
    CHECK_FALSE(layer.isDirty());
    const auto editTone = [&](const char* value) {
        REQUIRE(layer.beginUndoTransaction());
        tone() = value;
        layer.markDirty();
        layer.commitUndoTransaction();
        CHECK(layer.isDirty());
    };
    editTone("green");
    REQUIRE_MESSAGE(layer.save(), layer.lastError());
    CHECK_FALSE(layer.isDirty());
    editTone("gold");
    REQUIRE(layer.undo());
    CHECK(tone() == "green");
    CHECK_FALSE(layer.isDirty());
    REQUIRE(layer.undo());
    CHECK(tone() == "blue");
    CHECK(layer.isDirty());
    CHECK_FALSE(layer.canUndo());
}
