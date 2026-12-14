#pragma once

#include "framework/documents/IEditorDocument.h"
#include "runtime/axmol/PreviewRenderTarget.h"
#include "scene/SceneTypes.h"
#include "scene/canvas/SceneCanvas.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace ax
{
class Node;
}

namespace editor
{
class ScenePreviewRuntime final
{
public:
    ~ScenePreviewRuntime();

    void update(float deltaTime);
    void reset();
    void sync(const SceneNode& rootNode,
              DocumentId documentId,
              std::uint64_t contentRevision,
              const SceneCanvasFrame& frame,
              const ImVec2& pan,
              float zoom);
    void renderToTexture(const SceneCanvasFrame& frame);

    ax::Node* rootNode() const;
    ax::RenderTexture* renderTexture() const;
    int renderTextureRequestedWidth() const;
    int renderTextureRequestedHeight() const;
    int renderTextureCapacityWidth() const;
    int renderTextureCapacityHeight() const;

private:
    struct RuntimeNodeRecord
    {
        ax::Node* node = nullptr;
        std::string parentId;
        std::string type;
        std::string engineSignature;
        std::string updateSignature;
        bool isError = false;
        std::vector<std::string> childIds;
    };

    void ensureRoot();
    bool syncTree(const SceneNode& node);
    bool syncRuntimeNode(const SceneNode& node, const std::string& parentId, ax::Node& parentRuntime, int depth);
    bool syncRuntimeChildren(const SceneNode& node, ax::Node& runtimeNode, int depth);
    bool syncRuntimeChildOrder(const SceneNode& node, ax::Node& runtimeNode);
    void removeRuntimeSubtree(const std::string& nodeId);
    bool replaceRuntimeNode(const SceneNode& node, const std::string& parentId, ax::Node& parentRuntime, int depth);
    ax::Node* createRuntimeErrorNode(const SceneNode& node, const std::string& message);
    void syncRuntimeTransform(ax::Node& runtimeNode, const SceneNode& node);

    ax::Node* m_root = nullptr;
    ax::Node* m_contentRoot = nullptr;
    PreviewRenderTarget m_renderTarget{PreviewRenderTarget::ReleasePolicy::ReleaseOnly};
    std::unordered_map<std::string, RuntimeNodeRecord> m_runtimeNodes;
    DocumentId m_documentId;
    std::uint64_t m_contentRevision = 0;
};
}  // namespace editor
