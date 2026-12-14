#include "TestTempDirectory.h"
#include "doctest/doctest.h"
#include "documents/LayerDocument.h"
#include "rapidjson/istreamwrapper.h"
#include "rapidjson/pointer.h"

#include <fstream>
#include <vector>

TEST_CASE("LayerDocument preserves scene and shape components through save and reopen")
{
    const editor::test::TestTempDirectory files;
    const auto path = files.file("serialization.layer");

    std::ofstream input(path);
    input << R"({
        "root": {
            "name": 42, "size": {"width": 1280}, "scale": {"x": false, "y": 1.5},
            "visible": 0, "locked": 1, "opacity": 42.5,
            "children": [{
                "name": "Panel", "visible": false, "locked": true, "opacity": 73,
                "position": {"x": -4.5}, "positionZ": 6, "anchor": {"y": 0.25},
                "size": {"width": "bad", "height": 80}, "color": {"r": 0.5, "g": null, "a": 0.75}
            }]
        },
        "plugins": {"shape": {"shapes": [
            {"type": "Polygon", "name": "Area", "visible": false, "locked": true, "opacity": 91,
             "position": {"x": "bad", "y": 7.5}, "size": {"height": 45},
             "color": {"g": 0.25, "b": false}, "strokeColor": {"r": null, "b": 0.5},
             "points": [{"x": 3, "y": -2.5}, null, {"x": true, "y": 8}, {"x": -7}]},
            {"type": "Circle", "name": false, "visible": 0, "locked": 1, "opacity": true,
             "segments": 8.5, "radius": 12.5, "position": []},
            {"type": "Circle", "segments": 17, "opacity": -1}
        ]}}
    })";
    input.close();
    REQUIRE(input.good());

    const auto checkLayer = [](const editor::LayerDocument& layer) {
        const auto& root = layer.root();
        CHECK(root.name == "Root");
        CHECK((root.size == editor::SceneSize{1280, 640}));
        CHECK((root.scale == editor::SceneVec2{1, 1.5f}));
        CHECK(root.visible);
        CHECK_FALSE(root.locked);
        CHECK(root.opacity == 255);
        REQUIRE(root.children.size() == 1);
        const auto& child = root.children.front();
        CHECK(child.name == "Panel");
        CHECK_FALSE(child.visible);
        CHECK(child.locked);
        CHECK(child.opacity == 73);
        CHECK((child.position == editor::SceneVec2{-4.5f, 0}));
        CHECK(child.positionZ == 6);
        CHECK((child.anchor == editor::SceneVec2{0.5f, 0.25f}));
        CHECK((child.size == editor::SceneSize{0, 80}));
        CHECK((child.color == editor::SceneColor{0.5f, 1, 1, 0.75f}));

        const auto& shapes = layer.shapes();
        REQUIRE(shapes.size() == 3);
        const auto& polygon = shapes[0];
        CHECK(polygon.type == "Polygon");
        CHECK(polygon.name == "Area");
        CHECK_FALSE(polygon.visible);
        CHECK(polygon.locked);
        CHECK(polygon.opacity == 91);
        CHECK((polygon.position == editor::SceneVec2{0, 7.5f}));
        CHECK((polygon.size == editor::SceneSize{100, 45}));
        CHECK((polygon.color == editor::SceneColor{1, 0.25f, 1, 1}));
        CHECK((polygon.strokeColor == editor::SceneColor{104.f / 255, 180.f / 255, 0.5f, 1}));
        const std::vector<editor::SceneVec2> points = {{3, -2.5f}, {0, 0}, {0, 8}, {-7, 0}};
        CHECK(polygon.points == points);
        CHECK(shapes[1].name == "Circle");
        CHECK(shapes[1].visible);
        CHECK_FALSE(shapes[1].locked);
        CHECK(shapes[1].opacity == 255);
        CHECK(shapes[1].segments == 32);
        CHECK(shapes[1].radius == 12.5f);
        CHECK(shapes[1].position == editor::SceneVec2{});
        CHECK(shapes[2].segments == 17);
        CHECK(shapes[2].opacity == 0);
    };

    editor::LayerDocument layer;
    REQUIRE_MESSAGE(layer.open(path), layer.lastError());
    checkLayer(layer);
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
    CHECK(field("/root/size/height") == 640);
    CHECK(field("/root/children/0/position/x") == -4.5);
    CHECK(field("/root/children/0/color/a") == 0.75);
    CHECK(field("/root/children/0/opacity").IsInt());
    CHECK(field("/root/children/0/visible").IsFalse());
    CHECK(field("/plugins/shape/shapes/0/locked").IsTrue());
    CHECK(field("/plugins/shape/shapes/0/size/width") == 100);
    CHECK(field("/plugins/shape/shapes/0/strokeColor/b") == 0.5);
    CHECK(field("/plugins/shape/shapes/0/points/1/x") == 0);
    CHECK(field("/plugins/shape/shapes/0/points/2/y") == 8);
    CHECK(field("/plugins/shape/shapes/2/segments").IsInt());

    editor::LayerDocument reopened;
    REQUIRE_MESSAGE(reopened.open(path), reopened.lastError());
    checkLayer(reopened);
}
