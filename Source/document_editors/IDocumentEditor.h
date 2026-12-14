#pragma once

#include <string>
#include <string_view>
#include <typeindex>
#include <vector>

namespace editor
{
class EditorContext;
class IEditorDocument;

void drawDocumentInfoInspector(const IEditorDocument& document);

struct DocumentBottomPanelDescriptor
{
    std::string panelId;
    std::string title;
    bool openByDefault = true;
};

class IDocumentEditor
{
public:
    virtual ~IDocumentEditor() = default;

    virtual std::type_index documentType() const = 0;
    virtual void update(EditorContext&, IEditorDocument&, float) {}
    virtual void drawContent(EditorContext& context, IEditorDocument& document) = 0;
    virtual void drawInspector(EditorContext&, IEditorDocument& document) { drawDocumentInfoInspector(document); }
    virtual void onDeactivate(EditorContext&) {}

    virtual const std::vector<DocumentBottomPanelDescriptor>& bottomPanels() const;
    virtual void drawBottomPanel(EditorContext&, IEditorDocument&, std::string_view) {}
};
}  // namespace editor
