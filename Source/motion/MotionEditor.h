#pragma once

#include "motion/MotionTypes.h"
#include "framework/documents/IEditorDocument.h"

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>

namespace editor
{
class EditorContext;
class MotionDocument;
class MotionEditorSessionTest;

class MotionEditor
{
public:
    void update(EditorContext& context, MotionDocument& document, float deltaTime);
    void drawContent(EditorContext& context, MotionDocument& document);
    void drawInspector(EditorContext& context, MotionDocument& document);
    void deactivate(EditorContext& context);
    void onDocumentClosed(DocumentId id);

private:
    friend class MotionEditorSessionTest;
    struct DocumentIdHash
    {
        std::size_t operator()(DocumentId id) const noexcept { return std::hash<std::uint64_t>{}(id.value); }
    };
    struct Session
    {
        std::string motionFilter;
        std::string selectedMotionName;
        int selectedAnimation = -1;
        std::size_t boundRevision = 0;
    };
    void switchSession(EditorContext& context, DocumentId id);
    void drawMotionList(MotionDocument& document);
    void drawAnimationTable(EditorContext& context, MotionDocument& document);
    void syncSelection(EditorContext& context, MotionDocument& document);
    bool acceptAniDrop(MotionDocument& document, MotionAnimationEntry& entry);
    bool acceptBoxDrop(MotionDocument& document, std::string& boxField);

    DocumentId m_activeDocumentId;
    std::unordered_map<DocumentId, Session, DocumentIdHash> m_sessions;
    Session m_session;
};
}  // namespace editor
