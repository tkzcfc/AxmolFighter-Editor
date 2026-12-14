#include "app/BuiltinDocumentFeatures.h"

#include "asset_browser/Asset.h"
#include "document_editors/BehaviorTreeDocumentEditor.h"
#include "document_editors/BoxDocumentEditor.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "document_editors/FrameAnimationDocumentEditor.h"
#include "document_editors/LayerDocumentEditor.h"
#include "document_editors/MotionDocumentEditor.h"
#include "document_editors/TextDocumentEditor.h"
#include "documents/AniDocument.h"
#include "documents/BehaviorTreeDocument.h"
#include "documents/BoxDocument.h"
#include "documents/LayerDocument.h"
#include "documents/MotionDocument.h"
#include "documents/TextDocument.h"

#include "doctest/doctest.h"

#include <chrono>
#include <fstream>
#include <stdexcept>

namespace editor
{
namespace
{
template <class Document, class Editor>
void checkDocumentEditor(const DocumentEditorRegistry& editors, AssetKind kind)
{
    auto document = AssetFileTypeRegistry::instance().createDocument(kind);
    REQUIRE(dynamic_cast<Document*>(document.get()) != nullptr);
    CHECK(dynamic_cast<const Editor*>(editors.find(*document)) != nullptr);
}
}  // namespace

TEST_CASE("Built-in document factories resolve to their registered editors")
{
    DocumentEditorRegistry editors;
    registerBuiltinDocumentEditors(editors);
    checkDocumentEditor<LayerDocument, LayerDocumentEditor>(editors, AssetKind::Layer);
    checkDocumentEditor<AniDocument, FrameAnimationDocumentEditor>(editors, AssetKind::FrameAnimation);
    checkDocumentEditor<BoxDocument, BoxDocumentEditor>(editors, AssetKind::Box);
    checkDocumentEditor<MotionDocument, MotionDocumentEditor>(editors, AssetKind::Motion);
    checkDocumentEditor<BehaviorTreeDocument, BehaviorTreeDocumentEditor>(editors, AssetKind::BehaviorTree);
    checkDocumentEditor<TextDocument, TextDocumentEditor>(editors, AssetKind::Text);

    const auto& panels = editors.bottomPanels();
    REQUIRE(panels.size() == 2);
    CHECK(panels[0].panelId == "Animation Timeline");
    CHECK(panels[1].panelId == "Box Timeline");
    CHECK_THROWS_AS(registerBuiltinDocumentEditors(editors), std::runtime_error);
}

TEST_CASE("Built-in assets match the final extension case-insensitively")
{
    const auto& types = AssetFileTypeRegistry::instance();
    CHECK(types.createAssetForPath("test.LaYeR")->kind == AssetKind::Layer);
    CHECK(types.createAssetForPath("test.ANI")->kind == AssetKind::FrameAnimation);
    CHECK(types.createAssetForPath("test.BoX")->kind == AssetKind::Box);
    CHECK(types.createAssetForPath("test.MOTION")->kind == AssetKind::Motion);
    CHECK(types.createAssetForPath("test.BtReE")->kind == AssetKind::BehaviorTree);
    CHECK(types.createAssetForPath("ai_trees/test.btree.json")->kind == AssetKind::Text);
    CHECK(types.createAssetForPath("test.btree.bak")->kind == AssetKind::Unknown);
    CHECK(types.createAssetForPath("test.PNG")->kind == AssetKind::Texture);
    CHECK(types.createAssetForPath("test.FNT")->kind == AssetKind::BitmapFont);
    CHECK(types.createAssetForPath("test.TTF")->kind == AssetKind::TrueTypeFont);
    CHECK(types.createAssetForPath("test.OtF")->kind == AssetKind::TrueTypeFont);
    for (const char* path : {"a.txt", "a.JSON", "a.md", "a.ini", "a.cfg", "a.lua", "a.glsl", "a.vert", "a.frag",
                             "a.plist", "a.atlas"})
        CHECK(types.createAssetForPath(path)->kind == AssetKind::Text);
    CHECK(types.createAssetForPath("test.box.bak")->kind == AssetKind::Unknown);
    CHECK(types.findByExtension("test") == nullptr);

    for (AssetKind kind : {AssetKind::Texture, AssetKind::BitmapFont, AssetKind::TrueTypeFont, AssetKind::Unknown,
                           AssetKind::Folder, AssetKind::SpriteAtlas, AssetKind::SpriteFrame, AssetKind::Spine})
        CHECK(types.createDocument(kind) == nullptr);
}

TEST_CASE("Built-in creation menu preserves order, modal ids and opening policy")
{
    const auto& types = AssetFileTypeRegistry::instance();
    const auto creatable = types.creatableTypes();
    REQUIRE(creatable.size() == 5);
    const auto checkCreation = [&](size_t index, AssetKind kind, const char* modalId, const char* name, bool open) {
        const auto& type = *creatable[index];
        CHECK(type.kind == kind);
        REQUIRE(type.creation.has_value());
        CHECK(type.creation->modalId == modalId);
        CHECK(type.creation->defaultFileName == name);
        CHECK(type.creation->openAfterCreate == open);
    };
    checkCreation(0, AssetKind::Layer, "asset.create-layer", "NewLayer.layer", false);
    checkCreation(1, AssetKind::FrameAnimation, "asset.create-animation", "NewAnimation.ani", true);
    checkCreation(2, AssetKind::Box, "asset.create-box", "NewBox.box", true);
    checkCreation(3, AssetKind::Motion, "asset.create-motion", "NewMotion.motion", true);
    checkCreation(4, AssetKind::BehaviorTree, "asset.create-behavior-tree", "NewBehaviorTree.btree", true);

    std::filesystem::path name;
    std::string message;
    REQUIRE(types.resolveCreateFileName(*creatable[2], "sample.BOX", name, message));
    CHECK(name == "sample.BOX");
    REQUIRE(types.resolveCreateFileName(*creatable[2], "sample", name, message));
    CHECK(name == "sample.box");
    REQUIRE(types.resolveCreateFileName(*creatable[4], "sample", name, message));
    CHECK(name == "sample.btree");
    REQUIRE(types.resolveCreateFileName(*creatable[4], "Patrol.V2.BTREE", name, message));
    CHECK(name == "Patrol.V2.btree");
    REQUIRE(types.resolveCreateFileName(*creatable[4], "Patrol.BtReE", name, message));
    CHECK(name == "Patrol.btree");
}

TEST_CASE("Behavior tree and JSON dispatch depends only on the extension")
{
    const auto& types = AssetFileTypeRegistry::instance();
    const auto directory = std::filesystem::temp_directory_path() /
                           ("editor-tree-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    REQUIRE(std::filesystem::create_directory(directory));
    const auto path = directory / "sample.btree";
    std::string message;
    REQUIRE(types.createDefaultFile(AssetKind::BehaviorTree, path, message));
    const auto asset = types.createAssetForPath(path);
    REQUIRE(asset->kind == AssetKind::BehaviorTree);
    CHECK(asset->canOpenDocument());
    auto tree = types.createDocument(asset->kind);
    REQUIRE(tree->open(path));
    CHECK_FALSE(tree->isDirty());

    const auto json = directory / "sample.json";
    REQUIRE(std::filesystem::copy_file(path, json));
    const auto plain = types.createAssetForPath(json);
    REQUIRE(plain->kind == AssetKind::Text);
    CHECK(types.createDocument(plain->kind)->open(json));
    std::ofstream(path) << "{}";
    CHECK(types.createAssetForPath(path)->kind == AssetKind::BehaviorTree);
    CHECK_FALSE(tree->open(path));
    CHECK_FALSE(tree->lastError().empty());
    const auto mixed = directory / "ai_trees";
    REQUIRE(std::filesystem::create_directory(mixed));
    const auto other = mixed / "notes.json";
    std::ofstream(other) << R"({"notes":["one","two"]})";
    CHECK(types.createAssetForPath(other)->kind == AssetKind::Text);
    std::ofstream(other) << R"({"rootId":4,"nodes":[)";
    CHECK(types.createAssetForPath(other)->kind == AssetKind::Text);
    std::filesystem::remove(json);
    std::filesystem::remove(other);
    std::filesystem::remove(mixed);
    std::filesystem::remove(path);
    std::filesystem::remove(directory);
}
}  // namespace editor
