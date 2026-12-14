#include "app/BuiltinDocumentFeatures.h"

#include "asset_browser/AniAsset.h"
#include "asset_browser/BitmapFontAsset.h"
#include "asset_browser/BoxAsset.h"
#include "asset_browser/LayerAsset.h"
#include "asset_browser/MotionAsset.h"
#include "asset_browser/TextAsset.h"
#include "asset_browser/TextureAsset.h"
#include "asset_browser/TrueTypeFontAsset.h"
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
#include "rapidjson/document.h"
#include "rapidjson/istreamwrapper.h"

#include <fstream>
#include <functional>
#include <memory>
#include <stdexcept>

namespace editor
{
namespace
{
class BehaviorTreeAsset final : public Asset
{
public:
    BehaviorTreeAsset() : Asset(AssetKind::BehaviorTree) {}
    bool canOpenDocument() const override { return true; }
};

bool recognizesTreeAsset(const std::filesystem::path& path)
{
    if (!BehaviorTreeDocument::recognizes(path))
        return false;
    if (path.lexically_normal().parent_path().filename() != "ai_trees")
        return true;

    // 文档层将配置目录视作树源文件目录。明显是普通 JSON 的文件仍交给文本编辑器，
    // 无法解析的文件和缺少必填字段的树则交给树校验器，避免以文本方式覆盖坏树。
    std::ifstream file(path, std::ios::binary);
    rapidjson::IStreamWrapper input(file);
    rapidjson::Document root;
    root.ParseStream<rapidjson::kParseIterativeFlag | rapidjson::kParseValidateEncodingFlag>(input);
    if (root.HasParseError())
        return true;
    return root.IsObject() && (root.HasMember("rootId") ||
           (root.HasMember("nodes") && root.HasMember("version") && root.HasMember("id")));
}

struct BuiltinDocumentFeature
{
    AssetFileTypeDescriptor fileType;
    std::function<std::unique_ptr<IDocumentEditor>()> editorFactory;
};

const std::vector<BuiltinDocumentFeature>& builtinDocumentFeatures()
{
    // Catalog order determines both the creation menu and bottom panel order.
    static const std::vector<BuiltinDocumentFeature> features = {
        {{AssetKind::Texture, {".png"}, [] { return std::make_unique<TextureAsset>(); }}},
        {{AssetKind::Layer,
          {".layer"},
          [] { return std::make_unique<LayerAsset>(); },
          [] { return std::make_unique<LayerDocument>(); },
          AssetFileCreationDescriptor{"Layer File", "asset.create-layer", "Create Layer File", "NewLayer.layer",
                                      false, LayerDocument::createDefaultFile}},
         [] { return std::make_unique<LayerDocumentEditor>(); }},
        {{AssetKind::FrameAnimation,
          {".ani"},
          [] { return std::make_unique<AniAsset>(); },
          [] { return std::make_unique<AniDocument>(); },
          AssetFileCreationDescriptor{"Frame Animation", "asset.create-animation", "Create Frame Animation",
                                      "NewAnimation.ani", true, AniDocument::createDefaultFile}},
         [] { return std::make_unique<FrameAnimationDocumentEditor>(); }},
        {{AssetKind::Box,
          {".box"},
          [] { return std::make_unique<BoxAsset>(); },
          [] { return std::make_unique<BoxDocument>(); },
          AssetFileCreationDescriptor{"Combat Box", "asset.create-box", "Create Combat Box", "NewBox.box", true,
                                      BoxDocument::createDefaultFile}},
         [] { return std::make_unique<BoxDocumentEditor>(); }},
        {{AssetKind::Motion,
          {".motion"},
          [] { return std::make_unique<MotionAsset>(); },
          [] { return std::make_unique<MotionDocument>(); },
          AssetFileCreationDescriptor{"Motion Mapping", "asset.create-motion", "Create Motion Mapping",
                                      "NewMotion.motion", true, MotionDocument::createDefaultFile}},
         [] { return std::make_unique<MotionDocumentEditor>(); }},
        {{AssetKind::BitmapFont, {".fnt"}, [] { return std::make_unique<BitmapFontAsset>(); }}},
        {{AssetKind::TrueTypeFont, {".ttf", ".otf"}, [] { return std::make_unique<TrueTypeFontAsset>(); }}},
        {{AssetKind::BehaviorTree,
          {".json"},
          [] { return std::make_unique<BehaviorTreeAsset>(); },
          [] { return std::make_unique<BehaviorTreeDocument>(); },
          AssetFileCreationDescriptor{"Behavior Tree", "asset.create-behavior-tree", "Create Behavior Tree",
                                      "NewBehaviorTree.json", true, BehaviorTreeDocument::createDefaultFile},
          recognizesTreeAsset},
         [] { return std::make_unique<BehaviorTreeDocumentEditor>(); }},
        {{AssetKind::Text,
          {".txt", ".json", ".md", ".ini", ".cfg", ".lua", ".glsl", ".vert", ".frag", ".plist", ".atlas"},
          [] { return std::make_unique<TextAsset>(); },
          [] { return std::make_unique<TextDocument>(); }},
         [] { return std::make_unique<TextDocumentEditor>(); }},
    };
    return features;
}
}  // namespace

std::vector<AssetFileTypeDescriptor> builtinAssetFileTypes()
{
    std::vector<AssetFileTypeDescriptor> types;
    types.reserve(builtinDocumentFeatures().size());
    for (const auto& feature : builtinDocumentFeatures())
        types.push_back(feature.fileType);
    return types;
}

void registerBuiltinDocumentEditors(DocumentEditorRegistry& registry)
{
    std::string error;
    for (const auto& feature : builtinDocumentFeatures())
    {
        if (feature.editorFactory && !registry.registerEditor(feature.editorFactory(), error))
            throw std::runtime_error("Failed to register document editor: " + error);
    }
}
}  // namespace editor
