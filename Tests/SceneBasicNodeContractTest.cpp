#include "TestTempDirectory.h"
#include "doctest/doctest.h"
#include "documents/LayerDocument.h"
#include "rapidjson/istreamwrapper.h"
#include "rapidjson/pointer.h"

#include <fstream>

TEST_CASE("LayerDocument distinguishes new basic nodes from children with omitted fields")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("defaults.layer");
    std::ofstream(path) << R"({"root":{"children":[{"type":"Node"},{"type":"Object"},{"type":"Sprite"}]}})";

    editor::LayerDocument layer;
    REQUIRE_MESSAGE(layer.open(path), layer.lastError());
    REQUIRE(layer.root().children.size() == 3);
    for (const char* type : {"Node", "Object", "Sprite"})
        REQUIRE(layer.addChildOfType(layer.root().id, type) != nullptr);
    CHECK(layer.addChildOfType(layer.root().id, "Unknown") == nullptr);

    const auto& children = layer.root().children;
    REQUIRE(children.size() == 6);
    for (size_t i = 0; i < 3; ++i)
    {
        CHECK(children[i].type == children[i + 3].type);
        CHECK(children[i].size == editor::SceneSize{});
        CHECK((children[i].anchor == editor::SceneVec2{0.5f, 0.5f}));
        CHECK((children[i + 3].size == editor::SceneSize{100, 100}));
    }
    CHECK((children[4].anchor == editor::SceneVec2{0.5f, 0}));
    CHECK(children[1].object.noteFontSize == 16);
    for (size_t offset : {0, 3})
    {
        CHECK_FALSE(children[offset].node.drawFill);
        const auto& object = children[offset + 1].object;
        CHECK(object.previewSourceType == "Texture");
        CHECK(object.properties.empty());
        const auto& sprite = children[offset + 2].sprite;
        CHECK(sprite.sourceType == "Texture");
        CHECK(sprite.renderType == "Simple");
        CHECK(sprite.blendSrc.empty());
        CHECK(sprite.blendDst.empty());
        CHECK((sprite.sliceCenterOrigin == editor::SceneVec2{0.25f, 0.25f}));
        CHECK((sprite.sliceCenterSize == editor::SceneVec2{0.5f, 0.5f}));
    }
}

TEST_CASE("LayerDocument saves and reopens basic node data and skips unknown custom fields")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("basic.layer");
    std::ofstream(path) << R"({"root":{"children":[
        {"type":"Node","drawFill":true},
        {"type":"Object","object":{
            "previewSourceType":"SpriteFrame","previewImagePath":"item.png",
            "previewAtlasPath":"items.plist","previewFrameName":"coin",
            "note":"reward","noteFontSize":22,"noteOutlineEnabled":false,
            "properties":[{"key":"count","type":"Int","value":-3},
                          {"key":"rate","type":"Float","value":0.75},
                          {"key":"tag","type":"String","value":"007"}]}},
        {"type":"Sprite","sprite":{"imagePath":"panel.png","renderType":"Sliced",
            "sliceCenterOrigin":{"x":0.125,"y":0.375},"sliceCenterSize":{"x":0.75,"y":0.25},
            "blendSrc":"ONE","blendDst":"invalid"}},
        {"type":"Unknown","name":"Placeholder","drawFill":true}
    ]}})";

    const auto checkNodes = [](const editor::LayerDocument& layer) {
        const auto& nodes = layer.root().children;
        REQUIRE(nodes.size() == 4);
        CHECK(nodes[0].node.drawFill);
        const auto& object = nodes[1].object;
        CHECK(object.previewSourceType == "SpriteFrame");
        CHECK(object.previewImagePath == "item.png");
        CHECK(object.previewAtlasPath == "items.plist");
        CHECK(object.previewFrameName == "coin");
        CHECK(object.note == "reward");
        CHECK(object.noteFontSize == 22);
        CHECK_FALSE(object.noteOutlineEnabled);
        const auto& props = object.properties;
        REQUIRE(props.size() == 3);
        CHECK(props[0].key == "count");
        CHECK(props[0].type == "Int");
        CHECK(props[0].intValue == -3);
        CHECK(props[1].key == "rate");
        CHECK(props[1].type == "Float");
        CHECK(props[1].floatValue == 0.75f);
        CHECK(props[2].key == "tag");
        CHECK(props[2].type == "String");
        CHECK(props[2].stringValue == "007");
        const auto& sprite = nodes[2].sprite;
        CHECK(sprite.imagePath == "panel.png");
        CHECK(sprite.renderType == "Sliced");
        CHECK((sprite.sliceCenterOrigin == editor::SceneVec2{0.125f, 0.375f}));
        CHECK((sprite.sliceCenterSize == editor::SceneVec2{0.75f, 0.25f}));
        CHECK(sprite.blendSrc == "ONE");
        CHECK(sprite.blendDst.empty());
        CHECK(nodes[3].type == "Unknown");
        CHECK(nodes[3].name == "Placeholder");
        CHECK_FALSE(nodes[3].node.drawFill);
    };

    editor::LayerDocument layer;
    REQUIRE_MESSAGE(layer.open(path), layer.lastError());
    checkNodes(layer);
    layer.root().children[2].sprite.blendDst = "invalid-on-write";
    REQUIRE_MESSAGE(layer.save(), layer.lastError());

    std::ifstream file(path);
    rapidjson::IStreamWrapper stream(file);
    rapidjson::Document saved;
    saved.ParseStream(stream);
    REQUIRE(saved.IsObject());
    const auto field = [&](const char* key) -> const rapidjson::Value& {
        const auto* value = rapidjson::Pointer(key).Get(saved);
        REQUIRE_MESSAGE(value != nullptr, key);
        return *value;
    };
    CHECK(field("/root/children/0/drawFill").IsTrue());
    CHECK(field("/root/children/1/object/previewSourceType") == "SpriteFrame");
    CHECK(field("/root/children/1/object/previewImagePath") == "item.png");
    CHECK(field("/root/children/1/object/previewAtlasPath") == "items.plist");
    CHECK(field("/root/children/1/object/previewFrameName") == "coin");
    CHECK(field("/root/children/1/object/properties/0/value").IsInt());
    CHECK(field("/root/children/1/object/properties/1/value") == 0.75);
    CHECK(field("/root/children/1/object/properties/2/value") == "007");
    CHECK(field("/root/children/2/sprite/renderType") == "Sliced");
    CHECK(field("/root/children/2/sprite/sliceCenterOrigin/x") == 0.125);
    CHECK(field("/root/children/2/sprite/sliceCenterSize/y") == 0.25);
    CHECK(field("/root/children/2/sprite/blendSrc") == "ONE");
    CHECK(field("/root/children/2/sprite/blendDst") == "");
    CHECK(rapidjson::Pointer("/root/children/3/drawFill").Get(saved) == nullptr);

    editor::LayerDocument reopened;
    REQUIRE_MESSAGE(reopened.open(path), reopened.lastError());
    checkNodes(reopened);
}
