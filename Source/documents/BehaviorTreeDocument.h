#pragma once

#include "documents/DocumentEditHistory.h"
#include "documents/IEditorDocument.h"

#include <optional>
#include <vector>

namespace editor
{
struct BehaviorTreeNode
{
    int id = 0;
    std::string kind;
    std::vector<int> children;
    bool negate = false;
    int cooldownMs = 0;
    int value = 0;
    std::string action;
    std::string comment;
    bool positioned = false;
    float x = 0;
    float y = 0;
    int treeId = 0;

    bool operator==(const BehaviorTreeNode&) const = default;
};

struct BehaviorTreeData
{
    int id = 0;
    std::string name;
    int rootId = 0;
    std::vector<BehaviorTreeNode> nodes;

    bool operator==(const BehaviorTreeData&) const = default;
};

class BehaviorTreeDocument final : public IEditorDocument
{
public:
    bool open(const std::filesystem::path& path) override;
    bool save() override;
    bool isDirty() const override;
    std::string getDisplayName() const override;
    const std::filesystem::path& path() const override;
    std::string lastError() const override;
    bool canUndo() const override;
    bool undo() override;
    bool canRedo() const override;
    bool redo() override;

    static bool recognizes(const std::filesystem::path& path);
    static bool createDefaultFile(const std::filesystem::path& path, std::string& message);

    BehaviorTreeData& data();
    const BehaviorTreeData& data() const;
    bool beginEditTransaction();
    void commitEditTransaction();
    void cancelEditTransaction();
    void markDirty();
    std::size_t revision() const;
    std::string validate() const;

private:
    std::string validatedJson(std::string& json) const;

    std::filesystem::path m_path;
    BehaviorTreeData m_data;
    BehaviorTreeData m_savedData;
    DocumentEditHistory<BehaviorTreeData> m_history;
    std::string m_lastError;
    mutable std::optional<std::size_t> m_validatedRevision;
    mutable std::string m_validationError;
};
}  // namespace editor
