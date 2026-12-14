#include "document_editors/TextDocumentEditor.h"

#include "documents/TextDocument.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

namespace editor
{
std::type_index TextDocumentEditor::documentType() const
{
    return typeid(TextDocument);
}

void TextDocumentEditor::drawContent(EditorContext&, IEditorDocument& document)
{
    auto& text = static_cast<TextDocument&>(document);
    ImVec2 editorSize = ImGui::GetContentRegionAvail();
    if (editorSize.y < 120.0f)
        editorSize.y = 120.0f;

    if (ImGui::InputTextMultiline("##TextDocumentEditor", &text.content(), editorSize,
                                  ImGuiInputTextFlags_AllowTabInput))
    {
        text.markDirty();
    }
}
}  // namespace editor
