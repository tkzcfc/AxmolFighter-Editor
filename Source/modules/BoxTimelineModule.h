#pragma once

#include "combat/CombatBoxTypes.h"

#include <cstdint>

namespace editor
{
class BoxDocument;
class EditorContext;

class BoxTimelineEditor final
{
public:
    void draw(EditorContext& context, BoxDocument& document);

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
    int m_dragTrack = -1;
    int m_dragKey = -1;
    std::int32_t m_dragStartMouseTime = 0;
    BoxKey m_dragOriginalKey;
    int m_contextTrack = -1;
    int m_contextKey = -1;
};
}  // namespace editor
