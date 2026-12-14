#include "features/combat/session/BoxCanvasDrag.h"

#include "documents/BoxDocument.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace editor
{
namespace
{
CombatBox* boxAt(BoxDocument& document, int trackIndex, int keyIndex)
{
    auto& tracks = document.data().tracks;
    if (trackIndex < 0 || static_cast<std::size_t>(trackIndex) >= tracks.size())
        return nullptr;
    auto& keys = tracks[trackIndex].keys;
    if (keyIndex < 0 || static_cast<std::size_t>(keyIndex) >= keys.size())
        return nullptr;
    auto& box = keys[keyIndex].box;
    return box ? &*box : nullptr;
}
}  // namespace

void BoxCanvasDrag::reset() { *this = BoxCanvasDrag{}; }

void BoxCanvasDrag::begin(BoxDocument& document, int trackIndex, int keyIndex, float worldX, float worldZ,
                          bool positiveX, bool negativeX, bool positiveZ, bool negativeZ)
{
    if (active())
        return;
    const CombatBox* box = boxAt(document, trackIndex, keyIndex);
    if (!box)
        return;

    m_trackIndex = trackIndex;
    m_keyIndex = keyIndex;
    m_startX = worldX;
    m_startZ = worldZ;
    m_original = *box;
    m_edgeX = positiveX ? Edge::Positive : negativeX ? Edge::Negative : Edge::None;
    m_edgeZ = positiveZ ? Edge::Positive : negativeZ ? Edge::Negative : Edge::None;
    document.beginEditTransaction();
}

void BoxCanvasDrag::update(BoxDocument& document, float worldX, float worldZ)
{
    CombatBox* box = boxAt(document, m_trackIndex, m_keyIndex);
    if (!box)
        return;

    const auto dx = static_cast<std::int32_t>(std::lround(worldX - m_startX));
    const auto dz = static_cast<std::int32_t>(std::lround(worldZ - m_startZ));
    if (m_edgeX == Edge::Positive)
        box->size.x = std::max<std::int32_t>(1, m_original.size.x + dx);
    else if (m_edgeX == Edge::Negative)
    {
        box->pos.x = m_original.pos.x + dx;
        box->size.x = std::max<std::int32_t>(1, m_original.size.x - dx);
    }
    if (m_edgeZ == Edge::Positive)
        box->size.z = std::max<std::int32_t>(1, m_original.size.z + dz);
    else if (m_edgeZ == Edge::Negative)
    {
        box->pos.z = m_original.pos.z + dz;
        box->size.z = std::max<std::int32_t>(1, m_original.size.z - dz);
    }
    if (m_edgeX == Edge::None && m_edgeZ == Edge::None)
    {
        box->pos.x = m_original.pos.x + dx;
        box->pos.z = m_original.pos.z + dz;
    }
    document.markDirty();
}

void BoxCanvasDrag::finish(BoxDocument& document)
{
    if (!active())
        return;
    document.commitEditTransaction();
    reset();
}
}  // namespace editor
