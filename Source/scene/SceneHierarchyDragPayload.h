#pragma once

#include "framework/documents/IEditorDocument.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace editor
{
struct SceneHierarchyNodeDragPayload
{
    DocumentId sourceDocumentId;
    std::string nodeId;
};

inline std::vector<char> encodeSceneHierarchyNodeDragPayload(DocumentId documentId, const std::string& nodeId)
{
    std::vector<char> data(sizeof(documentId.value) + nodeId.size() + 1);
    std::memcpy(data.data(), &documentId.value, sizeof(documentId.value));
    std::memcpy(data.data() + sizeof(documentId.value), nodeId.c_str(), nodeId.size() + 1);
    return data;
}

inline bool decodeSceneHierarchyNodeDragPayload(const void* data,
                                                int dataSize,
                                                SceneHierarchyNodeDragPayload& payload)
{
    constexpr std::size_t headerSize = sizeof(std::uint64_t);
    if (!data || dataSize <= static_cast<int>(headerSize))
        return false;

    std::uint64_t sourceDocumentId = 0;
    std::memcpy(&sourceDocumentId, data, headerSize);
    const auto* nodeIdData = static_cast<const char*>(data) + headerSize;
    const std::size_t nodeIdSize = static_cast<std::size_t>(dataSize) - headerSize;
    const void* terminator = std::memchr(nodeIdData, '\0', nodeIdSize);
    if (sourceDocumentId == 0 || !terminator || terminator != nodeIdData + nodeIdSize - 1)
        return false;

    payload.sourceDocumentId = DocumentId{sourceDocumentId};
    payload.nodeId.assign(nodeIdData, nodeIdSize - 1);
    return !payload.nodeId.empty();
}

inline bool isSceneHierarchyNodeDragFromDocument(const SceneHierarchyNodeDragPayload& payload, DocumentId documentId)
{
    return payload.sourceDocumentId == documentId;
}
}  // namespace editor
