#include "document_editors/LayerDocumentEditor.h"

#include "core/EditorContext.h"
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

void LayerDocumentEditor::update(EditorContext& context, IEditorDocument& document, float deltaTime)
{
    auto& layer = static_cast<LayerDocument&>(document);
    activateDocument(context, layer).previewRuntime.update(deltaTime);
}

void LayerDocumentEditor::drawContent(EditorContext& context, IEditorDocument& document)
{
    auto& layer = static_cast<LayerDocument&>(document);
    activateDocument(context, layer);
    SceneContentExtensionHooks hooks = makeLayerSceneContentExtensionHooks(layer);
    m_sceneContentEditor.draw(context, layer, layer.documentId(), layer.loadRevision(), layer.getDisplayName(), hooks);
}

void LayerDocumentEditor::drawInspector(EditorContext& context, IEditorDocument& document)
{
    auto& layer = static_cast<LayerDocument&>(document);
    auto& inspector = activateDocument(context, layer).inspector;
    inspector.invalidateLostEdit(layer);
    ImGui::PushID((std::to_string(layer.documentId().value) + "/" + std::to_string(layer.loadRevision()) + "/" +
                   std::to_string(inspector.inputRevision)).c_str());
    struct InspectorScope
    {
        ~InspectorScope() { ImGui::PopID(); }
    } scope;
    if (layer.hasShapeSelection())
    {
        if (const LayerPluginEditor* shapeEditor = LayerPluginEditorRegistry::instance().find("shape"))
            shapeEditor->drawInspector(layer, inspector);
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
        editor->drawInspector(layer, *node, inspector);
    }
    else
    {
        registry.fallbackEditor().drawInspector(layer, *node, inspector);
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.36f, 0.28f, 1.0f), "Unknown node type: %s", node->type.c_str());
    }
}

void LayerDocumentEditor::onDeactivate(EditorContext& context)
{
    if (!m_activeDocumentId)
        return;
    auto* owner = dynamic_cast<LayerDocument*>(context.documents().findById(m_activeDocumentId));
    if (owner && owner->loadRevision() == m_sceneContentEditor.sessionFor(m_activeDocumentId).loadRevision)
        m_sceneContentEditor.deactivate(m_activeDocumentId, *owner, makeLayerSceneContentExtensionHooks(*owner));
    else
        discardDocument(m_activeDocumentId);
    m_activeDocumentId = {};
}

void LayerDocumentEditor::onDocumentClosed(EditorContext& context, DocumentId documentId)
{
    if (!documentId)
        return;

    if (m_activeDocumentId == documentId)
    {
        if (auto* owner = dynamic_cast<LayerDocument*>(context.documents().findById(documentId));
            owner && owner->loadRevision() == m_sceneContentEditor.sessionFor(documentId).loadRevision)
            m_sceneContentEditor.deactivate(documentId, *owner, makeLayerSceneContentExtensionHooks(*owner));
    }
    discardDocument(documentId);
}

void LayerDocumentEditor::discardDocument(DocumentId id)
{
    m_sceneContentEditor.onDocumentClosed(id);
    for (const auto& plugin : LayerPluginEditorRegistry::instance().editors())
        plugin->onDocumentClosed(id);
    if (m_activeDocumentId == id)
        m_activeDocumentId = {};
}

SceneContentSessionState& LayerDocumentEditor::activateDocument(EditorContext& context, LayerDocument& document)
{
    const DocumentId id = document.documentId();
    if (m_activeDocumentId != id)
    {
        onDeactivate(context);
        m_activeDocumentId = id;
    }
    for (DocumentId previous : m_sceneContentEditor.documentIds())
        if (!context.documents().findById(previous))
            discardDocument(previous);

    auto& session = m_sceneContentEditor.sessionFor(id);
    if (session.loadRevision != document.loadRevision())
    {
        // Reload already reset history. Drop stale gestures without committing against the new tree.
        session.resetForReload(document.loadRevision());
        for (const auto& plugin : LayerPluginEditorRegistry::instance().editors())
            plugin->onDocumentClosed(id);
    }
    return session;
}
}  // namespace editor
