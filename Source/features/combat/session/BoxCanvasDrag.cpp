#include "features/combat/session/BoxCanvasDrag.h"

#include "documents/BoxDocument.h"
#include "framework/documents/DocumentRegistry.h"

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

void BoxCanvasDrag::resetState() { *this = BoxCanvasDrag{}; }

void BoxCanvasDrag::begin(BoxDocument& document, int trackIndex, int keyIndex, float worldX, float worldZ,
                          bool positiveX, bool negativeX, bool positiveZ, bool negativeZ)
{
    if (active() || !document.documentId())
        return;
    const CombatBox* box = boxAt(document, trackIndex, keyIndex);
    if (!box)
        return;

    if (!document.beginEditTransaction())
        return;

    m_documentId = document.documentId();
    m_transactionGeneration = document.transactionGeneration();
    m_trackIndex = trackIndex;
    m_keyIndex = keyIndex;
    m_startX = worldX;
    m_startZ = worldZ;
    m_original = *box;
    m_edgeX = positiveX ? Edge::Positive : negativeX ? Edge::Negative : Edge::None;
    m_edgeZ = positiveZ ? Edge::Positive : negativeZ ? Edge::Negative : Edge::None;
}

void BoxCanvasDrag::update(DocumentRegistry& registry, BoxDocument& activeDocument, float worldX, float worldZ)
{
    if (!active())
        return;
    if (activeDocument.documentId() != m_documentId || activeDocument.isReadOnly())
    {
        cancel(registry);
        return;
    }

    auto* document = dynamic_cast<BoxDocument*>(registry.findById(m_documentId));
    if (!document || document->transactionGeneration() != m_transactionGeneration)
    {
        cancel(registry);
        return;
    }

    CombatBox* box = boxAt(*document, m_trackIndex, m_keyIndex);
    if (!box)
    {
        cancel(registry);
        return;
    }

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
    document->markDirty();
}

void BoxCanvasDrag::finish(DocumentRegistry& registry, BoxDocument& activeDocument)
{
    if (!active())
        return;
    if (activeDocument.documentId() != m_documentId || activeDocument.transactionGeneration() != m_transactionGeneration ||
        !boxAt(activeDocument, m_trackIndex, m_keyIndex))
    {
        cancel(registry);
        return;
    }
    if (auto* document = dynamic_cast<BoxDocument*>(registry.findById(m_documentId)))
        document->commitEditTransaction();
    resetState();
}

void BoxCanvasDrag::cancel(DocumentRegistry& registry)
{
    if (!active())
        return;
    // Reload and undo discard the old transaction. A new one may already be open.
    if (auto* document = dynamic_cast<BoxDocument*>(registry.findById(m_documentId));
        document && document->transactionGeneration() == m_transactionGeneration)
        document->cancelEditTransaction();
    resetState();
}
}  // namespace editor
