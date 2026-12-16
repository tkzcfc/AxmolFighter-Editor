#pragma once

#include "features/combat/domain/CombatBoxTypes.h"

namespace editor
{
class BoxDocument;
class BoxEditorSessionService;

class BoxEditActions
{
public:
    BoxEditActions(BoxDocument& document, BoxEditorSessionService& session);

    bool canAddKey() const;
    void addKey();
    void pasteKey(int trackIndex);
    void moveKey(int trackIndex, int keyIndex, BoxKey key);
    void clearKey(int trackIndex, int keyIndex);
    void deleteKey(int trackIndex, int keyIndex);
    void createKeyBox(int trackIndex, int keyIndex);
    void shiftKeys(int delta);

    void addTrack();
    void duplicateTrack();
    void pasteTrack();
    void addEvent();
    void setEventTime(int timeMs);
    void setDuration(int durationMs);

    void selectTrack(int trackIndex);
    void selectKey(int trackIndex, int keyIndex);
    void selectKeyAtTime(int timeMs);
    void selectEvent(int eventIndex);

private:
    bool hasTrack(int trackIndex) const;
    bool hasKey(int trackIndex, int keyIndex) const;

    BoxDocument& m_document;
    BoxEditorSessionService& m_session;
};
}  // namespace editor
