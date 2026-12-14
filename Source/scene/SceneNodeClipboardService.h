#pragma once

#include "core/IService.h"
#include "framework/documents/IEditorDocument.h"
#include "scene/SceneDocument.h"

#include <optional>

namespace editor
{
class SceneNodeClipboardService final : public IService
{
public:
    bool copyNode(const SceneDocument& document,
                  DocumentId documentId,
                  const std::string& nodeId);
    bool copySelectedNode(const SceneDocument& document, DocumentId documentId);
    bool pasteNode(SceneDocument& document, DocumentId documentId);
    bool pasteNode(SceneDocument& document, DocumentId documentId, const std::string& parentNodeId);
    void clear();
    bool hasNode() const;

private:
    struct Clipboard
    {
        SceneNodeCopyData copy;
        DocumentId sourceDocumentId;
    };

    std::optional<Clipboard> m_clipboard;
};
}  // namespace editor
