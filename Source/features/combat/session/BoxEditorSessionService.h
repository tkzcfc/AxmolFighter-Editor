#pragma once

#include "animation/AnimationPreviewController.h"
#include "features/combat/domain/CombatBoxTypes.h"
#include "core/IService.h"
#include "framework/documents/IEditorDocument.h"

#include <cstdint>
#include <map>
#include <string>

namespace editor
{
class BoxDocument;
class ProjectSettings;

class BoxEditorSessionService final : public IService
{
public:
    void bind(DocumentRegistry& registry, BoxDocument& document, const ProjectSettings& settings);
    void refresh(const ProjectSettings& settings);
    void clear();
    void discardDocument(DocumentId id);
    bool hasSession(DocumentId id) const;
    void update(float deltaTime);

    BoxDocument* document() const;
    AnimationPreviewController& preview();
    const AnimationPreviewController& preview() const;
    const std::string& previewError() const;

    std::int32_t playheadMs() const;
    void setPlayheadMs(std::int32_t value);
    bool isPlaying() const;
    void setPlaying(bool playing);
    // direction < 0 上一帧，> 0 下一帧，并停止播放。有动画帧边界时按帧，否则按 1ms。
    void stepFrame(int direction);

    int selectedTrack = -1;
    int selectedKey = -1;
    int selectedEvent = -1;
    int shiftKeysMs = 0;

    bool hasTrackClipboard() const;
    const BoxTrack& trackClipboard() const;
    void setTrackClipboard(const BoxTrack& track);
    void clearTrackClipboard();
    bool hasKeyClipboard() const;
    const BoxKey& keyClipboard() const;
    void setKeyClipboard(const BoxKey& key);
    void clearKeyClipboard();

private:
    struct DocumentIdLess
    {
        bool operator()(DocumentId left, DocumentId right) const { return left.value < right.value; }
    };

    struct DocumentSessionState
    {
        int selectedTrack = -1;
        int selectedKey = -1;
        int selectedEvent = -1;
        int shiftKeysMs = 0;
        std::int32_t playheadMs = 0;
        float playheadRemainder = 0.0f;
        bool playing = false;
    };

    void storeActiveSession();
    void restoreSession(DocumentId id);
    void resetActiveSession();

    DocumentRegistry* m_registry = nullptr;
    DocumentId m_documentId;
    std::map<DocumentId, DocumentSessionState, DocumentIdLess> m_sessions;
    std::int32_t m_playheadMs = 0;
    float m_playheadRemainder = 0.0f;
    bool m_playing = false;
    std::string m_previewError;
    AnimationPreviewController m_preview;
    bool m_hasTrackClipboard = false;
    bool m_hasKeyClipboard = false;
    BoxTrack m_trackClipboard;
    BoxKey m_keyClipboard;
};
}  // namespace editor
