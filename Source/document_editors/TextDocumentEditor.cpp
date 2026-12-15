#include "document_editors/TextDocumentEditor.h"

#include "documents/TextDocument.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

#include <string>

namespace editor
{
std::type_index TextDocumentEditor::documentType() const
{
    return typeid(TextDocument);
}

void TextDocumentEditor::drawContent(EditorContext&, IEditorDocument& document)
{
    auto& text = static_cast<TextDocument&>(document);
    const std::string documentId = std::to_string(document.documentId().value);
    ImGui::PushID(documentId.c_str());
    ImVec2 editorSize = ImGui::GetContentRegionAvail();
    if (editorSize.y < 120.0f)
        editorSize.y = 120.0f;

    if (ImGui::InputTextMultiline("##TextDocumentEditor", &text.content(), editorSize,
                                  text.isReadOnly() ? ImGuiInputTextFlags_ReadOnly : ImGuiInputTextFlags_AllowTabInput))
    {
        text.markDirty();
    }
    ImGui::PopID();
}
}  // namespace editor
