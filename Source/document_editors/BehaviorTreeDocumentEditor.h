#pragma once

#include "behavior_tree/BehaviorTreeTrace.h"
#include "document_editors/IDocumentEditor.h"
#include "scene/canvas/SceneCanvas.h"

#include <filesystem>
#include <unordered_map>

namespace editor
{
class BehaviorTreeDocument;

// 同一编辑器实例服务多个标签。视图与回放不属于可序列化数据，也不进撤销栈。
struct BehaviorTreeView
{
    std::filesystem::path path;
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

private:
    BehaviorTreeView& viewFor(BehaviorTreeDocument& document);
    void finishInactiveEdits(EditorContext& context, IEditorDocument* active);
    std::unordered_map<BehaviorTreeDocument*, BehaviorTreeView> m_views;
};
}  // namespace editor
