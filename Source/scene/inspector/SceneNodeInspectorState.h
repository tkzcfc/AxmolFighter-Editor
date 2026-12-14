#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace editor
{
class SceneDocument;

struct PreviewVariableDrafts
{
    std::map<std::string, std::string> keys;
    std::string error;
};

struct SceneNodeInspectorState
{
    std::string activeEditKey;
    std::uint64_t transactionGeneration = 0;
    std::uint64_t inputRevision = 0;
    std::map<std::string, PreviewVariableDrafts> previewVariablesByNode;

    bool ownsEdit(const SceneDocument& document) const;
    void clearEdit();
    void invalidateLostEdit(const SceneDocument& document);
    void finishEdit(SceneDocument& document);
};
}  // namespace editor
