#include "scene/SceneNodeClipboardService.h"

#include <utility>

namespace editor
{
namespace
{
constexpr SceneVec2 kSameDocumentPasteOffset{16.0f, -16.0f};
}

bool SceneNodeClipboardService::copyNode(const SceneDocument& document,
                                         DocumentId documentId,
                                         const std::string& nodeId)
{
    SceneNodeCopyData copy;
    if (!documentId || !document.copyNode(nodeId, copy))
    {
        clear();
        return false;
    }

    m_clipboard = Clipboard{std::move(copy), documentId};
    return true;
}

bool SceneNodeClipboardService::copySelectedNode(const SceneDocument& document,
                                                 DocumentId documentId)
{
    return copyNode(document, documentId, document.selectedNodeId());
}

bool SceneNodeClipboardService::pasteNode(SceneDocument& document, DocumentId documentId)
{
    if (!m_clipboard)
        return false;

    const bool sameDocument = m_clipboard->sourceDocumentId == documentId;
    const std::string preferredParentId = sameDocument ? m_clipboard->copy.parentNodeId : "root";
    return pasteNode(document, documentId, preferredParentId);
}

bool SceneNodeClipboardService::pasteNode(SceneDocument& document,
                                          DocumentId documentId,
                                          const std::string& parentNodeId)
{
    if (!m_clipboard)
        return false;

    const bool sameDocument = m_clipboard->sourceDocumentId == documentId;
    const SceneVec2 offset = sameDocument ? kSameDocumentPasteOffset : SceneVec2{};
    return document.pasteNodeCopy(m_clipboard->copy, parentNodeId, offset) != nullptr;
}

void SceneNodeClipboardService::clear()
{
    m_clipboard.reset();
}

bool SceneNodeClipboardService::hasNode() const
{
    return m_clipboard.has_value();
}
}  // namespace editor
