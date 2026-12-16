#include "features/combat/session/BoxEditActions.h"

#include "features/combat/session/BoxEditorSessionService.h"
#include "documents/BoxDocument.h"
#include "features/combat/domain/BoxTrackOperations.h"

#include <algorithm>
#include <string>
#include <utility>

namespace editor
{
BoxEditActions::BoxEditActions(BoxDocument& document, BoxEditorSessionService& session)
    : m_document(document), m_session(session)
{}

bool BoxEditActions::hasTrack(int trackIndex) const
{
    return trackIndex >= 0 && trackIndex < static_cast<int>(m_document.data().tracks.size());
}

bool BoxEditActions::hasKey(int trackIndex, int keyIndex) const
{
    return hasTrack(trackIndex) && keyIndex >= 0 &&
           keyIndex < static_cast<int>(m_document.data().tracks[trackIndex].keys.size());
}

bool BoxEditActions::canAddKey() const
{
    return !m_document.isReadOnly() && hasTrack(m_session.selectedTrack) && m_document.data().duration > 0;
}

void BoxEditActions::addKey()
{
    if (!canAddKey())
        return;
    BoxTrack& track = m_document.data().tracks[m_session.selectedTrack];
    m_session.selectedKey = static_cast<int>(box_track::upsertKeyAt(track, m_session.playheadMs()));
    m_document.markDirty();
}

void BoxEditActions::pasteKey(int trackIndex)
{
    if (m_document.isReadOnly() || !hasTrack(trackIndex) || m_document.data().duration <= 0 || !m_session.hasKeyClipboard())
        return;
    BoxTrack& track = m_document.data().tracks[trackIndex];
    BoxKey key = m_session.keyClipboard();
    key.timeMs = m_session.playheadMs();
    m_session.selectedKey = static_cast<int>(box_track::upsertKey(track, std::move(key)));
    m_session.selectedTrack = trackIndex;
    m_document.markDirty();
}

void BoxEditActions::moveKey(int trackIndex, int keyIndex, BoxKey key)
{
    if (m_document.isReadOnly() || !hasKey(trackIndex, keyIndex))
        return;
    BoxTrack& track = m_document.data().tracks[trackIndex];
    key.timeMs = std::clamp(key.timeMs, 0, std::max(0, m_document.data().duration - 1));
    track.keys.erase(track.keys.begin() + keyIndex);
    m_session.selectedTrack = trackIndex;
    m_session.selectedKey = static_cast<int>(box_track::upsertKey(track, std::move(key)));
    m_document.markDirty();
    m_session.setPlayheadMs(track.keys[m_session.selectedKey].timeMs);
}

void BoxEditActions::clearKey(int trackIndex, int keyIndex)
{
    if (m_document.isReadOnly() || !hasKey(trackIndex, keyIndex))
        return;
    m_document.data().tracks[trackIndex].keys[keyIndex].box.reset();
    m_document.markDirty();
}

void BoxEditActions::deleteKey(int trackIndex, int keyIndex)
{
    if (m_document.isReadOnly() || !hasKey(trackIndex, keyIndex))
        return;
    auto& keys = m_document.data().tracks[trackIndex].keys;
    keys.erase(keys.begin() + keyIndex);
    if (m_session.selectedTrack == trackIndex && m_session.selectedKey == keyIndex)
        m_session.selectedKey = -1;
    m_document.markDirty();
}

void BoxEditActions::createKeyBox(int trackIndex, int keyIndex)
{
    if (m_document.isReadOnly() || !hasKey(trackIndex, keyIndex))
        return;
    BoxKey& key = m_document.data().tracks[trackIndex].keys[keyIndex];
    if (key.box)
        return;
    key.box = box_track::defaultCombatBox();
    m_document.markDirty();
}

void BoxEditActions::shiftKeys(int delta)
{
    if (m_document.isReadOnly() || !hasTrack(m_session.selectedTrack))
        return;
    auto& keys = m_document.data().tracks[m_session.selectedTrack].keys;
    if (keys.empty())
        return;
    const int minimumDelta = -keys.front().timeMs;
    const int maximumDelta = m_document.data().duration - 1 - keys.back().timeMs;
    if (minimumDelta > maximumDelta)
        return;
    delta = std::clamp(delta, minimumDelta, maximumDelta);
    for (BoxKey& key : keys)
        key.timeMs += delta;
    if (hasKey(m_session.selectedTrack, m_session.selectedKey))
        m_session.setPlayheadMs(keys[m_session.selectedKey].timeMs);
    m_document.markDirty();
}

void BoxEditActions::addTrack()
{
    if (m_document.isReadOnly())
        return;
    auto& tracks = m_document.data().tracks;
    tracks.push_back({"track" + std::to_string(tracks.size() + 1), "hitbox", {}});
    m_document.markDirty();
    m_session.selectedTrack = static_cast<int>(tracks.size() - 1);
    m_session.selectedKey = -1;
}

void BoxEditActions::duplicateTrack()
{
    if (m_document.isReadOnly() || !hasTrack(m_session.selectedTrack))
        return;
    auto& tracks = m_document.data().tracks;
    BoxTrack copy = tracks[m_session.selectedTrack];
    copy.name += " Copy";
    tracks.insert(tracks.begin() + m_session.selectedTrack + 1, std::move(copy));
    m_document.markDirty();
    ++m_session.selectedTrack;
}

void BoxEditActions::pasteTrack()
{
    if (m_document.isReadOnly() || !hasTrack(m_session.selectedTrack) || !m_session.hasTrackClipboard())
        return;
    BoxTrack copy = m_session.trackClipboard();
    copy.name += " Copy";
    m_document.data().tracks[m_session.selectedTrack] = std::move(copy);
    m_document.normalizeKeys();
    m_document.markDirty();
}

void BoxEditActions::addEvent()
{
    if (m_document.isReadOnly())
        return;
    auto& events = m_document.data().events;
    events.push_back({m_session.playheadMs(), "event", ""});
    m_document.markDirty();
    m_session.selectedEvent = static_cast<int>(events.size() - 1);
}

void BoxEditActions::setEventTime(int timeMs)
{
    if (m_document.isReadOnly())
        return;
    auto& data = m_document.data();
    if (m_session.selectedEvent < 0 || m_session.selectedEvent >= static_cast<int>(data.events.size()))
        return;
    data.events[m_session.selectedEvent].timeMs = std::clamp(timeMs, 0, data.duration);
    m_document.markDirty();
}

void BoxEditActions::setDuration(int durationMs)
{
    if (m_document.isReadOnly())
        return;
    m_document.data().duration = std::max(0, durationMs);
    m_document.normalizeToDuration();
    m_document.markDirty();
}

void BoxEditActions::selectTrack(int trackIndex)
{
    if (trackIndex != -1 && !hasTrack(trackIndex))
        return;
    m_session.selectedTrack = trackIndex;
    m_session.selectedKey = -1;
    m_session.selectedEvent = -1;
}

void BoxEditActions::selectKey(int trackIndex, int keyIndex)
{
    if (!hasKey(trackIndex, keyIndex))
        return;
    m_session.selectedTrack = trackIndex;
    m_session.selectedKey = keyIndex;
    m_session.selectedEvent = -1;
    m_session.setPlayheadMs(m_document.data().tracks[trackIndex].keys[keyIndex].timeMs);
}

void BoxEditActions::selectEvent(int eventIndex)
{
    if (eventIndex < 0 || eventIndex >= static_cast<int>(m_document.data().events.size()))
        return;
    m_session.selectedEvent = eventIndex;
    m_session.selectedTrack = -1;
    m_session.selectedKey = -1;
}

void BoxEditActions::selectKeyAtTime(int timeMs)
{
    if (!hasTrack(m_session.selectedTrack))
        return;
    const auto& track = m_document.data().tracks[m_session.selectedTrack];
    if (track.keys.empty())
        return;
    // Use the same active-key rule as playback, including empty keys.
    const BoxKey* key = resolveBoxKeyAt(track, timeMs);
    const int index   = key ? static_cast<int>(key - track.keys.data()) : 0;
    selectKey(m_session.selectedTrack, index);
}
}  // namespace editor
