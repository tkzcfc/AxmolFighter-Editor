#pragma once

#include "asset_browser/AssetKind.h"

#include <cstdint>
#include <cstddef>

namespace editor
{
inline constexpr const char* kAssetDragPayloadType       = "ASSET_BROWSER_ITEM";
inline constexpr const char* kAssetDragBatchPayloadType  = "ASSET_BROWSER_ITEMS";
inline constexpr std::size_t kMaxAssetDragBatchItems     = 64;
inline constexpr std::size_t kAssetDragPathCapacity      = 260;
inline constexpr std::size_t kAssetDragExtensionCapacity = 32;
inline constexpr std::size_t kAssetDragFrameNameCapacity = 260;

struct AssetDragPayload
{
    AssetKind kind                              = AssetKind::Unknown;
    char relativePath[kAssetDragPathCapacity]   = {};
    char extension[kAssetDragExtensionCapacity] = {};
    char atlasPath[kAssetDragPathCapacity]      = {};
    char frameName[kAssetDragFrameNameCapacity] = {};
    int width                                   = 0;
    int height                                  = 0;
    int sourceWidth                             = 0;
    int sourceHeight                            = 0;
};

struct AssetDragPayloadBatch
{
    std::uint32_t count = 0;
    AssetDragPayload items[kMaxAssetDragBatchItems];

    std::size_t boundedCount() const { return count < kMaxAssetDragBatchItems ? count : kMaxAssetDragBatchItems; }
};

inline const AssetDragPayload* decodeAssetDragPayload(const void* data, std::size_t size)
{
    if (!data || size != sizeof(AssetDragPayload))
        return nullptr;
    return static_cast<const AssetDragPayload*>(data);
}

// Borrow the original batch. Iterate up to boundedCount() even if the stored count exceeds capacity.
inline const AssetDragPayloadBatch* decodeAssetDragPayloadBatch(const void* data, std::size_t size)
{
    if (!data || size != sizeof(AssetDragPayloadBatch))
        return nullptr;
    const auto* batch = static_cast<const AssetDragPayloadBatch*>(data);
    return batch->count == 0 ? nullptr : batch;
}
}  // namespace editor
