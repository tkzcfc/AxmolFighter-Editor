#pragma once

#include "document_editors/IDocumentEditor.h"

namespace editor
{
class TextDocumentEditor final : public IDocumentEditor
{
public:
    std::type_index documentType() const override;
    void drawContent(EditorContext& context, IEditorDocument& document) override;
};
}  // namespace editor
