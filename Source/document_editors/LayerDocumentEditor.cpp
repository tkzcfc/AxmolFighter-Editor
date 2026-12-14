#include "document_editors/LayerDocumentEditor.h"

#include "documents/LayerDocument.h"
#include "imgui.h"
#include "layer/LayerPluginEditor.h"
#include "layer/LayerSceneContentExtension.h"
#include "scene/node_editors/SceneNodeEditor.h"

namespace editor
{
std::type_index LayerDocumentEditor::documentType() const
{
    return typeid(LayerDocument);
}

void LayerDocumentEditor::update(EditorContext&, IEditorDocument&, float deltaTime)
{
    m_sceneContentEditor.update(deltaTime);
}

void LayerDocumentEditor::drawContent(EditorContext& context, IEditorDocument& document)
{
    auto& layer = static_cast<LayerDocument&>(document);
    SceneContentExtensionHooks hooks = makeLayerSceneContentExtensionHooks(layer);
    m_sceneContentEditor.draw(context, layer, layer.getDisplayName(), layer.path(), hooks);
}

void LayerDocumentEditor::drawInspector(EditorContext&, IEditorDocument& document)
{
    auto& layer = static_cast<LayerDocument&>(document);
    if (layer.hasShapeSelection())
    {
        if (const LayerPluginEditor* shapeEditor = LayerPluginEditorRegistry::instance().find("shape"))
            shapeEditor->drawInspector(layer, m_activeSceneEditKey);
        else
            ImGui::TextDisabled("Shape plugin is not registered.");
        return;
    }

    SceneNode* node = layer.selectedNode();
    if (!node)
    {
        ImGui::TextDisabled("No node selected.");
        return;
    }

    const SceneNodeEditorRegistry& registry = SceneNodeEditorRegistry::instance();
    if (const SceneNodeEditor* editor = registry.find(node->type))
    {
        editor->drawInspector(layer, *node, m_activeSceneEditKey);
    }
    else
    {
        registry.fallbackEditor().drawInspector(layer, *node, m_activeSceneEditKey);
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.36f, 0.28f, 1.0f), "Unknown node type: %s", node->type.c_str());
    }
}

void LayerDocumentEditor::onDeactivate(EditorContext&)
{
    m_sceneContentEditor.reset();
}
}  // namespace editor
