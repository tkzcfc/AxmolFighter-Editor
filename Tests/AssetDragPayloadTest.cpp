#include "asset_browser/AssetDragPayload.h"
#include "doctest/doctest.h"

namespace editor
{
TEST_CASE("Single asset decoding requires non-null data of the exact payload size")
{
    AssetDragPayload asset{};
    CHECK(decodeAssetDragPayload(nullptr, sizeof(asset)) == nullptr);
    CHECK(decodeAssetDragPayload(&asset, 0) == nullptr);
    CHECK(decodeAssetDragPayload(&asset, sizeof(asset) - 1) == nullptr);
    CHECK(decodeAssetDragPayload(&asset, sizeof(asset) + 1) == nullptr);
    CHECK(decodeAssetDragPayload(&asset, sizeof(asset)) == &asset);
}

TEST_CASE("Asset batch decoding rejects empty or incorrectly sized payloads and bounds iteration")
{
    AssetDragPayloadBatch batch{};
    CHECK(decodeAssetDragPayloadBatch(nullptr, sizeof(batch)) == nullptr);
    CHECK(decodeAssetDragPayloadBatch(&batch, sizeof(batch)) == nullptr);
    batch.count = 1;
    CHECK(decodeAssetDragPayloadBatch(&batch, 0) == nullptr);
    CHECK(decodeAssetDragPayloadBatch(&batch, sizeof(batch) - 1) == nullptr);
    CHECK(decodeAssetDragPayloadBatch(&batch, sizeof(batch) + 1) == nullptr);
    CHECK(decodeAssetDragPayloadBatch(&batch, sizeof(batch)) == &batch);
    CHECK(batch.boundedCount() == 1);

    batch.count = kMaxAssetDragBatchItems;
    CHECK(batch.boundedCount() == kMaxAssetDragBatchItems);
    ++batch.count;
    const auto* decoded = decodeAssetDragPayloadBatch(&batch, sizeof(batch));
    REQUIRE(decoded == &batch);
    CHECK(decoded->boundedCount() == kMaxAssetDragBatchItems);
    CHECK(batch.count == kMaxAssetDragBatchItems + 1);
}
}  // namespace editor
