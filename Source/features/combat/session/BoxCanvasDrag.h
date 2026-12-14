#pragma once

#include "features/combat/domain/CombatBoxTypes.h"
#include "framework/documents/IEditorDocument.h"

namespace editor
{
class BoxDocument;
class DocumentRegistry;

class BoxCanvasDrag
{
public:
    bool active() const { return static_cast<bool>(m_documentId); }
    void begin(BoxDocument& document, int trackIndex, int keyIndex, float worldX, float worldZ,
               bool positiveX, bool negativeX, bool positiveZ, bool negativeZ);
    void update(DocumentRegistry& registry, BoxDocument& activeDocument, float worldX, float worldZ);
    void finish(DocumentRegistry& registry, BoxDocument& activeDocument);
    void cancel(DocumentRegistry& registry);

private:
    enum class Edge { None, Positive, Negative };

    void resetState();

    DocumentId m_documentId;
    std::size_t m_transactionGeneration = 0;
    int m_trackIndex = -1;
    int m_keyIndex = -1;
    float m_startX = 0.0f;
    float m_startZ = 0.0f;
    CombatBox m_original;
    Edge m_edgeX = Edge::None;
    Edge m_edgeZ = Edge::None;
};
}  // namespace editor
