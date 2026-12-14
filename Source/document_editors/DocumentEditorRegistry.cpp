#include "document_editors/DocumentEditorRegistry.h"

#include "core/EditorContext.h"

#include <algorithm>

namespace editor
{
bool DocumentEditorRegistry::registerEditor(std::unique_ptr<IDocumentEditor> editor, std::string& error)
{
    error.clear();
    if (!editor)
    {
        error = "Document editor is null.";
        return false;
    }
    const std::type_index type = editor->documentType();
    if (m_editors.contains(type))
    {
        error = "A document editor is already registered for this document type.";
        return false;
    }
    for (const DocumentBottomPanelDescriptor& panel : editor->bottomPanels())
    {
        if (panel.panelId.empty() || panel.title.empty())
        {
            error = "Document bottom panel id and title are required.";
            return false;
        }
        if (m_panelOwners.contains(panel.panelId))
        {
            error = "A document bottom panel is already registered with id: " + panel.panelId;
            return false;
        }
    }

    IDocumentEditor* rawEditor = editor.get();
    for (const DocumentBottomPanelDescriptor& panel : editor->bottomPanels())
    {
        m_panelOwners.emplace(panel.panelId, rawEditor);
        m_bottomPanels.push_back(panel);
    }
    m_editors.emplace(type, std::move(editor));
    return true;
}

IDocumentEditor* DocumentEditorRegistry::synchronizeActiveDocument(EditorContext& context, IEditorDocument* document)
{
    const DocumentId documentId = document ? document->documentId() : DocumentId{};
    IDocumentEditor* editor      = document ? find(*document) : nullptr;
    if (documentId != m_activeDocumentId || editor != m_activeEditor)
    {
        if (m_activeEditor)
            m_activeEditor->onDeactivate(context);
        m_activeDocumentId = documentId;
        m_activeEditor     = editor;
    }

    const auto& documents = context.documents().documents();
    if (std::equal(m_observedDocumentIds.begin(), m_observedDocumentIds.end(), documents.begin(), documents.end(),
                   [](DocumentId id, const auto& entry) { return id == entry->documentId(); }))
        return m_activeEditor;

    std::vector<DocumentId> closedDocumentIds;
    for (DocumentId observedId : m_observedDocumentIds)
        if (!context.documents().findById(observedId))
            closedDocumentIds.push_back(observedId);

    m_observedDocumentIds.clear();
    m_observedDocumentIds.reserve(documents.size());
    for (const auto& entry : documents)
        m_observedDocumentIds.push_back(entry->documentId());

    for (DocumentId closedId : closedDocumentIds)
        for (const auto& [type, registeredEditor] : m_editors)
            registeredEditor->onDocumentClosed(context, closedId);

    return m_activeEditor;
}

IDocumentEditor* DocumentEditorRegistry::find(IEditorDocument& document)
{
    const auto it = m_editors.find(std::type_index(typeid(document)));
    return it == m_editors.end() ? nullptr : it->second.get();
}

const IDocumentEditor* DocumentEditorRegistry::find(const IEditorDocument& document) const
{
    const auto it = m_editors.find(std::type_index(typeid(document)));
    return it == m_editors.end() ? nullptr : it->second.get();
}

IDocumentEditor* DocumentEditorRegistry::findPanelOwner(const std::string& panelId)
{
    const auto it = m_panelOwners.find(panelId);
    return it == m_panelOwners.end() ? nullptr : it->second;
}

const IDocumentEditor* DocumentEditorRegistry::findPanelOwner(const std::string& panelId) const
{
    const auto it = m_panelOwners.find(panelId);
    return it == m_panelOwners.end() ? nullptr : it->second;
}

const std::vector<DocumentBottomPanelDescriptor>& DocumentEditorRegistry::bottomPanels() const
{
    return m_bottomPanels;
}
}  // namespace editor
