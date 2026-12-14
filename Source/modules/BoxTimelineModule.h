#pragma once

#include "features/combat/domain/CombatBoxTypes.h"
#include "framework/documents/IEditorDocument.h"

#include <cstdint>

namespace editor
{
class BoxDocument;
class DocumentRegistry;
class EditorContext;

class BoxTimelineEditor final
{
public:
    void draw(EditorContext& context, BoxDocument& document);
    void onDocumentChanged(DocumentId documentId, DocumentRegistry& registry);
    void cancelDrag(DocumentRegistry& registry);
    void discardDocument(DocumentRegistry& registry, DocumentId id);

private:
    struct Frame;
    struct TrackRow;

    enum class DragMode
    {
        None,
        Key
    };

    void drawToolbar(Frame& frame);
    void handleShortcuts(Frame& frame, bool canAddKey);
    void drawTable(Frame& frame);
    void handleRowInput(Frame& frame, const TrackRow& row);
    void drawKeyContextMenu(Frame& frame, const TrackRow& row);
    void updateDrag(Frame& frame, const TrackRow& row);
    void finishDrag();

    DragMode m_dragMode = DragMode::None;
    DocumentId m_dragDocumentId;
    std::size_t m_dragGeneration = 0;
    int m_dragTrack = -1;
    int m_dragKey = -1;
    std::int32_t m_dragStartMouseTime = 0;
    BoxKey m_dragOriginalKey;
    int m_contextTrack = -1;
    int m_contextKey = -1;
    DocumentId m_contextDocumentId;
};
}  // namespace editor
