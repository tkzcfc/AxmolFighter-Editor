#pragma once

#include "combat/CombatBoxTypes.h"

namespace editor
{
class BoxDocument;

class BoxCanvasDrag
{
public:
    bool active() const { return m_trackIndex >= 0; }
    void reset();
    void begin(BoxDocument& document, int trackIndex, int keyIndex, float worldX, float worldZ,
               bool positiveX, bool negativeX, bool positiveZ, bool negativeZ);
    void update(BoxDocument& document, float worldX, float worldZ);
    void finish(BoxDocument& document);

private:
    enum class Edge { None, Positive, Negative };

    int m_trackIndex = -1;
    int m_keyIndex = -1;
    float m_startX = 0.0f;
    float m_startZ = 0.0f;
    CombatBox m_original;
    Edge m_edgeX = Edge::None;
    Edge m_edgeZ = Edge::None;
};
}  // namespace editor
