#pragma once

#include "framework/documents/IEditorDocument.h"

#include <cstddef>
#include <string>

namespace editor
{
class BoxDocument;
class EditorContext;
class DocumentRegistry;

class BoxInspector
{
public:
    void draw(EditorContext& context, BoxDocument& document);
    void cancelActiveEdit(DocumentRegistry& registry);

private:
    void drawBoxProperties(BoxDocument& document, int trackIndex, int keyIndex);
    bool beginPropertyEdit(BoxDocument& document, const char* key);
    void finishPropertyEdit(BoxDocument& document, bool changed);

    std::string m_activePropertyEdit;
    DocumentId m_activePropertyEditDocumentId;
    std::size_t m_transactionGeneration = 0;
    DocumentId m_lastKeyListDocumentId;
    std::size_t m_lastKeyListLoadGeneration = 0;
    int m_lastKeyListTrack                  = -1;
    int m_lastKeyListSelection              = -1;
};
}  // namespace editor
