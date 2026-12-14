#pragma once

#include "asset_browser/AssetDragPayload.h"
#include "imgui.h"

namespace editor
{
// The caller owns the drag target and consumes the borrowed data before EndDragDropTarget().
inline const AssetDragPayload* acceptAssetDrop()
{
    const auto* payload = ImGui::AcceptDragDropPayload(kAssetDragPayloadType);
    return payload ? decodeAssetDragPayload(payload->Data, payload->DataSize) : nullptr;
}

inline const AssetDragPayloadBatch* acceptAssetBatchDrop()
{
    const auto* payload = ImGui::AcceptDragDropPayload(kAssetDragBatchPayloadType);
    return payload ? decodeAssetDragPayloadBatch(payload->Data, payload->DataSize) : nullptr;
}
}  // namespace editor
