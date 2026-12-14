#include "behavior_tree/BehaviorTreeTrace.h"

#include "imgui.h"
#include "mugen/conf/battle/AiTreeDef.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <tuple>
#include <utility>

namespace editor
{
namespace
{
constexpr std::string_view kHeader = "frame\tentity\ttreeId\tnodeId\tbranch\tstatus";
constexpr std::size_t kMaxBytes    = 32 * 1024 * 1024;
constexpr std::size_t kMaxRows     = 1'000'000;
constexpr const char* kSizeError   = "Trace exceeds 32 MiB. Export a shorter recording.";

std::string_view takeLine(std::string_view& input)
{
    const auto end = input.find('\n');
    auto line      = input.substr(0, end);
    input.remove_prefix(end == input.npos ? input.size() : end + 1);
    if (end != input.npos && !line.empty() && line.back() == '\r')
        line.remove_suffix(1);
    return line;
}

template <typename T>
bool readNumber(std::string_view text, T& value)
{
    if (text.empty() || text.front() == '-')
        return false;
    const auto end    = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

struct StatusStyle
{
    const char* name;
    ImVec4 color;
};

constexpr StatusStyle kStatuses[] = {
    {"success", {0.45f, 0.88f, 0.55f, 1.0f}},
    {"failure", {1.00f, 0.43f, 0.43f, 1.0f}},
    {"running", {0.42f, 0.72f, 1.00f, 1.0f}},
    {"skipped", {0.65f, 0.67f, 0.71f, 1.0f}},
};

int readStatus(std::string_view text)
{
    for (int i = 0; i < static_cast<int>(std::size(kStatuses)); ++i)
    {
        if (text == kStatuses[i].name)
            return i;
    }
    return -1;
}
}  // namespace

bool BehaviorTreeTrace::fail(std::string message)
{
    // A failed reload must not leave the previous recording's highlights on the canvas.
    m_error = std::move(message);
    m_rows.clear();
    m_entities.clear();
    m_frames.clear();
    m_executionOrder.clear();
    m_treeId = 0;
    return false;
}

bool BehaviorTreeTrace::load(std::string_view path, int treeId)
{
    if (path.empty() || path.size() > kMaxPath)
        return fail("Enter a trace file path up to 4096 bytes long.");
    if (path.size() >= 2 && path.front() == '"' && path.back() == '"')
        path = path.substr(1, path.size() - 2);

    const auto file = std::filesystem::u8path(path.begin(), path.end());
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec))
        return fail("Trace file not found. Check the path and file permissions.");
    const auto size = std::filesystem::file_size(file, ec);
    if (ec || size > kMaxBytes)
        return fail(ec ? "Cannot read the trace file size." : kSizeError);
    std::ifstream stream(file, std::ios::binary);
    std::string text(static_cast<std::size_t>(size), '\0');
    if (!stream.read(text.data(), static_cast<std::streamsize>(size)) || stream.peek() != EOF || stream.bad())
        return fail("Could not read the complete trace. Check permissions and wait for the export to finish.");
    return parse(text, treeId);
}

bool BehaviorTreeTrace::parse(std::string_view tsv, int treeId)
{
    if (tsv.size() > kMaxBytes)
        return fail(kSizeError);
    if (takeLine(tsv) != kHeader)
        return fail("Line 1: expected tab-separated frame, entity, treeId, nodeId, branch, status.");

    m_rows.clear();
    while (!tsv.empty())
    {
        if (m_rows.size() == kMaxRows)
            return fail("Trace exceeds 1,000,000 rows. Export a shorter recording.");
        Row row{};
        row.line = static_cast<int>(m_rows.size()) + 2;
        const auto invalid = [&](const char* message) {
            return fail("Line " + std::to_string(row.line) + ": " + message);
        };
        auto line = takeLine(tsv);
        std::array<std::string_view, 5> numbers;
        for (auto& field : numbers)
        {
            const auto tab = line.find('\t');
            if (tab == line.npos)
                return invalid("expected six tab-separated fields.");
            field = line.substr(0, tab);
            line.remove_prefix(tab + 1);
        }
        if (line.find('\t') != line.npos)
            return invalid("expected six tab-separated fields.");
        if (!readNumber(numbers[0], row.frame))
            return invalid("expected an unsigned frame number.");
        if (!readNumber(numbers[1], row.entity))
            return invalid("expected an unsigned entity ID.");
        if (!readNumber(numbers[2], row.treeId) || row.treeId == 0)
            return invalid("expected a positive treeId.");
        if (!readNumber(numbers[3], row.nodeId) || row.nodeId == 0)
            return invalid("expected a positive nodeId.");
        if (numbers[4] == "-1")
            row.branch = -1;
        else if (!readNumber(numbers[4], row.branch))
            return invalid("expected branch -1 (root) or a zero-based branch index.");
        if (row.branch >= mugen::conf::battle::kMaxAiBranches)
            return invalid("branch index exceeds the AI tree limit.");
        row.statusIndex = readStatus(line);
        if (row.statusIndex < 0)
            return invalid("expected success, failure, running or skipped.");
        if (row.branch == -1 && line == "skipped")
            return invalid("the root node cannot be skipped.");
        m_rows.push_back(row);
    }
    if (m_rows.empty())
        return fail("No node records after the trace header.");

    // Keep each frame contiguous and searchable by node ID, even when CLI rows are interleaved.
    const auto key = [](const Row& row) { return std::tie(row.treeId, row.entity, row.frame, row.nodeId); };
    std::sort(m_rows.begin(), m_rows.end(), [&](const Row& a, const Row& b) { return key(a) < key(b); });
    const auto duplicate = std::adjacent_find(m_rows.begin(), m_rows.end(),
                                              [&](const Row& a, const Row& b) { return key(a) == key(b); });
    if (duplicate != m_rows.end())
    {
        const int line = std::max(duplicate->line, (duplicate + 1)->line);
        return fail("Line " + std::to_string(line) + ": duplicate node for this tree, entity and frame.");
    }
    m_error.clear();
    m_treeId = 0;
    selectTree(treeId);
    return true;
}

void BehaviorTreeTrace::selectTree(int treeId)
{
    if (treeId == m_treeId && treeId != 0)
        return;
    m_treeId = treeId;
    m_entities.clear();
    m_frames.clear();
    m_executionOrder.clear();
    auto first = std::lower_bound(m_rows.begin(), m_rows.end(), treeId,
                                  [](const Row& row, int id) { return row.treeId < id; });
    for (auto it = first; it != m_rows.end() && it->treeId == treeId; ++it)
    {
        const int index = static_cast<int>(it - m_rows.begin());
        if (it == first || it->entity != (it - 1)->entity)
            m_entities.push_back({index, index});
        m_entities.back().end = index + 1;
    }
    if (!m_entities.empty())
        selectEntity(0);
}

bool BehaviorTreeTrace::selectEntity(int index)
{
    if (index < 0 || index >= static_cast<int>(m_entities.size()))
        return false;
    m_entityIndex = index;
    m_frames.clear();
    const auto entity = m_entities[index];
    for (int i = entity.begin; i < entity.end; ++i)
    {
        if (i == entity.begin || m_rows[i].frame != m_rows[i - 1].frame)
            m_frames.push_back({i, i});
        m_frames.back().end = i + 1;
    }
    return selectFrame(0);
}

bool BehaviorTreeTrace::selectFrame(int index)
{
    if (index < 0 || index >= static_cast<int>(m_frames.size()))
        return false;
    m_frameIndex     = index;
    const auto frame = m_frames[index];
    m_executionOrder.resize(frame.end - frame.begin);
    std::iota(m_executionOrder.begin(), m_executionOrder.end(), frame.begin);
    std::sort(m_executionOrder.begin(), m_executionOrder.end(),
              [&](int a, int b) { return m_rows[a].line < m_rows[b].line; });
    return true;
}

const char* BehaviorTreeTrace::status(int nodeId) const
{
    if (m_frames.empty())
        return nullptr;
    const auto frame = m_frames[m_frameIndex];
    const auto end   = m_rows.begin() + frame.end;
    const auto found = std::lower_bound(m_rows.begin() + frame.begin, end, nodeId,
                                        [](const Row& row, int id) { return row.nodeId < id; });
    return found != end && found->nodeId == nodeId ? kStatuses[found->statusIndex].name : nullptr;
}

void BehaviorTreeTrace::draw(int treeId)
{
    selectTree(treeId);
    ImGui::PushID(this);
    char title[128] = "Execution trace";
    if (!m_frames.empty())
    {
        const auto& row = m_rows[m_frames[m_frameIndex].begin];
        std::snprintf(title, sizeof(title), "Execution trace    Entity %llu    Frame %llu",
                      static_cast<unsigned long long>(row.entity), static_cast<unsigned long long>(row.frame));
    }
    else if (!m_error.empty())
        std::snprintf(title, sizeof(title), "Execution trace    Load failed");
    else if (!m_rows.empty())
        std::snprintf(title, sizeof(title), "Execution trace    No records for tree %d", treeId);

    if (ImGui::TreeNodeEx("Trace", ImGuiTreeNodeFlags_CollapsingHeader, "%s", title))
        drawControls(treeId);
    ImGui::PopID();
}

void BehaviorTreeTrace::drawControls(int treeId)
{
    const auto& style = ImGui::GetStyle();
    const float gap   = style.ItemSpacing.x;
    const float pad   = style.FramePadding.x * 2.0f;
    const bool loaded = !m_rows.empty();
    const float tools = ImGui::CalcTextSize("Load").x + pad + gap +
                        (loaded ? ImGui::CalcTextSize("Clear").x + pad + gap : 0.0f);
    ImGui::SetNextItemWidth(-tools);
    const bool enter = ImGui::InputTextWithHint("##Path", "Paste trace.tsv path", m_path, sizeof(m_path),
                                                 ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SetItemTooltip("Load a local TSV trace (up to 32 MiB and 1,000,000 rows).");
    ImGui::SameLine();
    if (ImGui::Button("Load") || enter)
        load(m_path, treeId);
    if (loaded)
    {
        ImGui::SameLine();
        if (ImGui::Button("Clear"))
            *this = BehaviorTreeTrace{};
    }
    if (!m_error.empty())
        ImGui::TextWrapped("%s", m_error.c_str());
    if (m_frames.empty())
        return;

    auto entityLabel = [&](int index) {
        return "Entity " + std::to_string(m_rows[m_entities[index].begin].entity);
    };
    const float width = ImGui::GetContentRegionAvail().x;
    const int last    = static_cast<int>(m_entities.size()) - 1;
    const float combo = ImGui::CalcTextSize(entityLabel(last).c_str()).x + pad + ImGui::GetFrameHeight();
    const bool wide   = width >= combo + ImGui::GetFontSize() * 24.0f;
    ImGui::SetNextItemWidth(wide ? combo : -1.0f);
    if (ImGui::BeginCombo("##Entity", entityLabel(m_entityIndex).c_str()))
    {
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(m_entities.size()));
        clipper.IncludeItemByIndex(m_entityIndex);
        while (clipper.Step())
        {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
            {
                const bool selected = i == m_entityIndex;
                if (ImGui::Selectable(entityLabel(i).c_str(), selected) && !selected)
                    selectEntity(i);
                if (selected)
                    ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    if (wide)
        ImGui::SameLine();

    const int count = static_cast<int>(m_frames.size());
    ImGui::BeginDisabled(m_frameIndex == 0);
    if (ImGui::ArrowButton("Previous", ImGuiDir_Left))
        selectFrame(m_frameIndex - 1);
    ImGui::SetItemTooltip("Previous recorded frame");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(m_frameIndex == count - 1);
    if (ImGui::ArrowButton("Next", ImGuiDir_Right))
        selectFrame(m_frameIndex + 1);
    ImGui::SetItemTooltip("Next recorded frame");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(count == 1);
    ImGui::SetNextItemWidth(-1.0f);
    int position = m_frameIndex + 1;
    char format[48];
    std::snprintf(format, sizeof(format), "%%d / %d", count);
    if (ImGui::SliderInt("##Timeline", &position, 1, count, format, ImGuiSliderFlags_AlwaysClamp))
        selectFrame(position - 1);
    ImGui::SetItemTooltip("Recorded frame index. Ctrl+click to enter an index.");
    ImGui::EndDisabled();

    ImGui::Text("Frame %llu", static_cast<unsigned long long>(m_rows[m_frames[m_frameIndex].begin].frame));
    float remaining = width - ImGui::GetItemRectSize().x;
    for (const auto& item : kStatuses)
    {
        const float labelWidth = ImGui::CalcTextSize(item.name).x;
        if (remaining >= gap + labelWidth)
        {
            ImGui::SameLine();
            remaining -= gap + labelWidth;
        }
        else
            remaining = width - labelWidth;
        ImGui::TextColored(item.color, "%s", item.name);
    }
    ImGui::SetItemTooltip("Nodes without a recorded status were unvisited.");
    if (ImGui::TreeNode("Details", "All nodes (%zu), including inlined subtrees", m_executionOrder.size()))
    {
        drawDetails();
        ImGui::TreePop();
    }
}

void BehaviorTreeTrace::drawDetails() const
{
    const int count    = static_cast<int>(m_executionOrder.size());
    const float height = (ImGui::GetTextLineHeight() + ImGui::GetStyle().CellPadding.y * 2) *
                         static_cast<float>(std::min(count, 5) + 1) + 2.0f;
    if (!ImGui::BeginTable("Records", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, height)))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Node ID");
    ImGui::TableSetupColumn("Branch");
    ImGui::TableSetupColumn("Status");
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin(count);
    while (clipper.Step())
    {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
        {
            const auto& row = m_rows[m_executionOrder[i]];
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("%d", row.nodeId);
            ImGui::TableSetColumnIndex(1);
            if (row.branch == -1)
                ImGui::TextUnformatted("Root");
            else
                ImGui::Text("%d", row.branch);
            ImGui::TableSetColumnIndex(2);
            const auto& item = kStatuses[row.statusIndex];
            ImGui::TextColored(item.color, "%s", item.name);
        }
    }
    ImGui::EndTable();
}
}  // namespace editor
