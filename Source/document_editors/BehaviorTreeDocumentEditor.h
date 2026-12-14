#pragma once

#include "behavior_tree/BehaviorTreeTrace.h"
#include "document_editors/IDocumentEditor.h"
#include "framework/documents/IEditorDocument.h"
#include "scene/canvas/SceneCanvas.h"

#include <cstdint>
#include <functional>
#include <unordered_map>

namespace editor
{
class BehaviorTreeDocument;
struct BehaviorTreeDocumentEditorTestAccess;

// 同一编辑器实例服务多个标签。视图与回放不属于可序列化数据，也不进撤销栈。
struct BehaviorTreeView
{
    BehaviorTreeTrace trace;
    SceneCanvasViewState camera;
    int selected = 0;
    int linkFrom = 0;
    int dragging = 0;
    ImVec2 grabOffset;
    bool fit = true;
    bool focus = false;
    bool firstView = true;
    std::string feedback;
    std::string validation;
    std::size_t revision = 0;
    ImGuiID editingField = 0;
    int editFrame = 0;
};

class BehaviorTreeDocumentEditor final : public IDocumentEditor
{
public:
    std::type_index documentType() const override;
    void update(EditorContext& context, IEditorDocument& document, float deltaTime) override;
    void drawContent(EditorContext& context, IEditorDocument& document) override;
    void drawInspector(EditorContext& context, IEditorDocument& document) override;
    void onDeactivate(EditorContext& context) override;
    void onDocumentClosed(EditorContext& context, DocumentId documentId) override;

private:
    friend struct BehaviorTreeDocumentEditorTestAccess;

    struct DocumentIdHash
    {
        std::size_t operator()(DocumentId id) const noexcept { return std::hash<std::uint64_t>{}(id.value); }
    };

    static void pushDocumentId(DocumentId id);
    BehaviorTreeView* viewFor(BehaviorTreeDocument& document);
    void finishInactiveEdits(EditorContext& context, IEditorDocument* active);
    std::unordered_map<DocumentId, BehaviorTreeView, DocumentIdHash> m_views;
};
}  // namespace editor
