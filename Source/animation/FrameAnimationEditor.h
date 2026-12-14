#pragma once

#include "animation/AnimationTypes.h"
#include "documents/IEditorDocument.h"
#include "scene/canvas/SceneCanvas.h"

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace ax
{
class Sprite;
class SpriteFrame;
}  // namespace ax

namespace editor
{
class AniDocument;
class EditorContext;
class FrameAnimationEditorSessionTest;
struct AnimationFrameData;

class FrameAnimationEditor
{
public:
    FrameAnimationEditor();
    ~FrameAnimationEditor();

    void update(EditorContext& context, AniDocument& document, float deltaTime);
    void prepare(EditorContext& context, AniDocument& document);
    void drawContent(EditorContext& context, AniDocument& document);
    void drawInspector(EditorContext& context, AniDocument& document);
    void drawTimeline(EditorContext& context, AniDocument& document);
    void deactivate(EditorContext& context);
    void onDocumentClosed(DocumentId id);

private:
    friend class FrameAnimationEditorSessionTest;
    struct DocumentIdHash
    {
        std::size_t operator()(DocumentId id) const noexcept { return std::hash<std::uint64_t>{}(id.value); }
    };
    struct Session
    {
        std::size_t selectedFrame = 0;
        bool playing = false;
        bool finished = false;
        bool currentLoop = true;
        float frameElapsedMs = 0.0f;
        std::vector<ax::SpriteFrame*> previewFrames;
        std::vector<int> frameDelaysMs;
        std::size_t seenDocumentRevision = 0;
        std::size_t loadGeneration = 0;
        std::string previewError;
        SceneCanvasViewState viewState;
        std::string activeToolId = "animation.frame";
        std::string previewVariableKeyEdit;
        std::string previewVariableKeyBuffer;
        std::string previewVariableError;
    };
    void switchSession(DocumentId id);
    void pruneClosedSessions(EditorContext& context);
    void cancelActiveDrag(EditorContext& context);
    bool beginFrameDrag(AniDocument& document, const ImVec2& mouseWorld, const SceneVec2& frameOffset);
    void updateFrameDrag(AniDocument& document, AnimationFrameData& frame, const ImVec2& mouseWorld);
    void finishFrameDrag(AniDocument& document);
    bool ownsActiveFrameDrag(const AniDocument& document) const;
    void releaseSprite();
    void clearSessionPreview(Session& session);
    ax::SpriteFrame* resolveFrame(const AniDocument& document,
                                  const AnimationFrameData& frame,
                                  std::string& error) const;
    void rebuildPreview(AniDocument& document, bool startPlaying);
    void startPlayback(AniDocument& document);
    void clearPreviewFrames();
    void showSelectedFrame(AniDocument& document);
    void setSelectedFrame(AniDocument& document, std::size_t index);
    void stopPlayback(AniDocument& document);
    void drawPreview(EditorContext& context, AniDocument& document);
    void drawAnimationCanvas(AniDocument& document, float height);
    void drawCanvasToolbar(float height);
    void pauseForEditing();
    bool acceptFrameDrop(AniDocument& document, std::size_t insertIndex, bool replace);

    ax::Sprite* m_sprite = nullptr;
    DocumentId m_activeDocumentId;
    std::unordered_map<DocumentId, Session, DocumentIdHash> m_sessions;
    Session m_session;
    DocumentId m_dragOwnerId;
    std::size_t m_dragTransactionGeneration = 0;
    ImVec2 m_dragStartWorld;
    SceneVec2 m_dragStartFrameOffset;
};
}  // namespace editor
