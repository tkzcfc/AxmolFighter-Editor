#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace editor
{
class BehaviorTreeTrace
{
public:
    void draw(int treeId);
    const char* status(int nodeId) const;

    // The same selection model is usable without an ImGui context. Indices count recorded entries only.
    bool load(std::string_view path, int treeId);
    bool parse(std::string_view tsv, int treeId);
    const std::string& error() const { return m_error; }
    void selectTree(int treeId);
    bool selectEntity(int index);
    bool selectFrame(int index);

private:
    struct Row
    {
        std::uint64_t entity;
        std::uint64_t frame;
        int treeId;
        int nodeId;
        int branch;
        int line;
        int statusIndex;
    };

    struct Range
    {
        int begin;
        int end;
    };

    bool fail(std::string message);
    void drawControls(int treeId);
    void drawDetails() const;

    // One extra byte lets a truncated paste fail the length check instead of opening a different path.
    static constexpr std::size_t kMaxPath = 4096;
    char m_path[kMaxPath + 2]{};
    std::string m_error;
    std::vector<Row> m_rows;
    std::vector<Range> m_entities;
    std::vector<Range> m_frames;
    std::vector<int> m_executionOrder;
    int m_treeId      = 0;
    int m_entityIndex = 0;
    int m_frameIndex  = 0;
};
}  // namespace editor
