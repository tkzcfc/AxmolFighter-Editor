#include "document_editors/BehaviorTreeDocumentEditor.h"

#include "core/EditorContext.h"
#include "core/ShortcutRouting.h"
#include "documents/BehaviorTreeDocument.h"
#include "misc/cpp/imgui_stdlib.h"
#include "mugen/conf/battle/AiTreeDef.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_set>

namespace editor
{
namespace
{
using namespace mugen::conf::battle;
using Node = BehaviorTreeNode;
using Tree = BehaviorTreeData;
using View = BehaviorTreeView;
using Positions = std::unordered_map<int, ImVec2>;

constexpr float kWidth = 184.0f;
constexpr float kHeight = 62.0f;
constexpr float kColumn = kWidth + 36.0f;
constexpr float kRow = kHeight + 48.0f;
// 超过单精度网格可分辨的范围时只限制预览，不改源坐标。
constexpr float kPreviewExtent = 1'000'000.0f;
constexpr ImU32 kSelected = IM_COL32(255, 207, 112, 255);
constexpr const char* kSubTreeTraceHint = "子树展开后没有独立状态，请在 Execution trace 查看展开节点。";

const AiNodeDescriptor* descriptor(std::string_view kind)
{
    for (const auto& info : kAiNodeDescriptors)
        if (info.name == kind)
            return &info;
    return nullptr;
}

const char* description(std::string_view kind)
{
    if (kind == "SubTree")
        return "引用子树";
    const auto* info = descriptor(kind);
    if (!info)
        return "未知类型";
    switch (info->kind)
    {
    case AiNodeKind::Selector: return "任一成功";
    case AiNodeKind::Sequence: return "依次执行";
    case AiNodeKind::Always: return "始终成立";
    case AiNodeKind::Alerted: return "已警戒";
    case AiNodeKind::Provoked: return "已被激怒";
    case AiNodeKind::HasTarget: return "有目标";
    case AiNodeKind::TargetInSight: return "目标在视野内";
    case AiNodeKind::TargetOutsideChase: return "目标在追击范围外";
    case AiNodeKind::SkillReady: return "技能就绪";
    case AiNodeKind::LastActionIs: return "上次动作";
    case AiNodeKind::HpBelowPercent: return "生命低于";
    case AiNodeKind::ChancePercent: return "概率判断";
    case AiNodeKind::EnterAlert: return "进入警戒";
    case AiNodeKind::Idle: return "待机";
    case AiNodeKind::CastWakeSkill: return "尝试警觉技能";
    case AiNodeKind::CastIdleSkill: return "尝试待机技能";
    case AiNodeKind::CastBestSkill: return "选择普通技能";
    case AiNodeKind::Chase: return "追击";
    case AiNodeKind::Patrol: return "巡逻";
    case AiNodeKind::Wander: return "游走";
    }
    return "未知类型";
}

std::string label(std::string_view kind)
{
    return std::string(description(kind)) + "  " + std::string(kind);
}

bool composite(const Node& node)
{
    const auto* info = descriptor(node.kind);
    return info && info->maxChildren > 0;
}

Node* findNode(Tree& tree, int id)
{
    const auto it = std::find_if(tree.nodes.begin(), tree.nodes.end(), [id](const Node& n) { return n.id == id; });
    return it == tree.nodes.end() ? nullptr : &*it;
}

Node* parentOf(Tree& tree, int id)
{
    for (auto& n : tree.nodes)
        if (std::find(n.children.begin(), n.children.end(), id) != n.children.end())
            return &n;
    return nullptr;
}

// 根的每个分支占一行，同行从左到右执行，嵌套条件组向下展开。
// 坐标缺省时仅计算视图位置，打开文档、定位和缩放都不改源数据。
Positions layout(Tree& tree, bool preservePositions)
{
    Positions positions;
    float nextY = 0.0f;
    const auto place = [&](auto& self, int id, float x, float y, bool branch) -> float {
        const auto* node = findNode(tree, id);
        if (!node || !positions.emplace(id, ImVec2(x, y)).second)
            return x;
        nextY = std::max(nextY, y + kRow);
        float nextX = branch ? x + kColumn : x;
        for (int child : node->children)
            nextX = self(self, child, nextX, branch ? y : y + kRow, false);
        return std::max(nextX, x + kColumn);
    };
    if (const Node* root = findNode(tree, tree.rootId))
    {
        positions.emplace(root->id, ImVec2());
        for (int branch : root->children)
            place(place, branch, kColumn, nextY, true);
        positions[root->id].y = std::max(0.0f, (nextY - kRow) * 0.5f);
    }
    for (const auto& node : tree.nodes)
        if (!positions.count(node.id) && !parentOf(tree, node.id))
            place(place, node.id, kColumn, nextY, true);
    for (const auto& node : tree.nodes)
    {
        if (!positions.count(node.id))
            place(place, node.id, kColumn, nextY, true);
    }
    if (!preservePositions)
        return positions;

    // 固定手工摆放的卡片，给没有坐标的新节点找空位。按数组顺序处理，避免散列表顺序影响布局。
    std::vector<ImVec2> occupied;
    for (const auto& node : tree.nodes)
        if (node.positioned)
        {
            positions[node.id] = {std::clamp(node.x, -kPreviewExtent, kPreviewExtent),
                                  std::clamp(node.y, -kPreviewExtent, kPreviewExtent)};
            occupied.push_back(positions.at(node.id));
        }
    if (occupied.empty())
        return positions;
    for (const auto& node : tree.nodes)
    {
        if (node.positioned)
            continue;
        auto& point = positions.at(node.id);
        while (std::any_of(occupied.begin(), occupied.end(), [&](ImVec2 p) {
            return std::abs(p.x - point.x) < kWidth + 10 && std::abs(p.y - point.y) < kHeight + 10;
        }))
            point.y += kRow;
        occupied.push_back(point);
    }
    return positions;
}

void finishEdit(BehaviorTreeDocument& doc, View& view)
{
    if (view.editingField || view.dragging)
        doc.commitEditTransaction();
    view.editingField = 0;
    view.dragging = view.linkFrom = 0;
}

// 控件先编辑副本。首个变化发生时文档仍是原值，整次输入只产生一次撤销。
template <typename T, typename Widget>
void editField(BehaviorTreeDocument& doc, View& view, T& field, Widget widget)
{
    T value = field;
    const bool changed = widget(value);
    const ImGuiID id = ImGui::GetItemID();
    if (changed && value != field)
    {
        if (view.editingField != id)
        {
            finishEdit(doc, view);
            doc.beginEditTransaction();
            view.editingField = id;
        }
        field = std::move(value);
        doc.markDirty();
    }
    if (view.editingField == id)
    {
        view.editFrame = ImGui::GetFrameCount();
        if (!ImGui::IsItemActive())
            finishEdit(doc, view);
    }
}

void setKind(Node& node, std::string_view kind)
{
    node.kind = kind;
    const auto* info = descriptor(kind);
    if (!info || !info->allowNegate)
        node.negate = false;
    if (!info || !info->allowCooldown)
        node.cooldownMs = 0;
    node.value = info && info->parameter == AiNodeParameter::Percent ? 50 : 0;
    node.action = info && info->parameter == AiNodeParameter::Action ? std::string(kAiActionNames.front()) : "";
    node.treeId = 0;
}

// 只在根下提供分支和子树。分支内新增条件插在概率判断、警戒和动作之前。
bool allowed(Tree& tree, const Node& parent, std::string_view kind)
{
    if (parent.id == tree.rootId)
        return kind == "Sequence" || kind == "SubTree";
    const auto* info = descriptor(kind);
    if (!info || !composite(parent))
        return false;
    const auto* grandparent = parentOf(tree, parent.id);
    if (grandparent && grandparent->id == tree.rootId)
        return true;
    return info->maxChildren || (info->allowNegate && kind != "ChancePercent");
}

void attach(Tree& tree, Node& parent, const Node& node)
{
    const auto order = [](std::string_view kind) {
        if (kind == "ChancePercent")
            return 1;
        if (kind == "EnterAlert")
            return 2;
        const auto* info = descriptor(kind);
        return info && info->allowCooldown ? 3 : 0;
    };
    const auto before = std::find_if(parent.children.begin(), parent.children.end(), [&](int child) {
        const auto* existing = findNode(tree, child);
        return existing && order(node.kind) < order(existing->kind);
    });
    parent.children.insert(before, node.id);
}

int availableId(Tree& tree)
{
    int id = 1;
    while (findNode(tree, id))
        ++id;
    return id;
}

void addNode(BehaviorTreeDocument& doc, View& view, Node& parent, std::string_view kind)
{
    finishEdit(doc, view);
    auto& tree = doc.data();
    Node node{};
    node.id = availableId(tree);
    setKind(node, kind);
    attach(tree, parent, node);
    view.selected = node.id;
    view.focus = true;
    tree.nodes.push_back(std::move(node));
    doc.markDirty();
}

std::vector<int> subtree(Tree& tree, int id)
{
    std::vector<int> result{id};
    std::unordered_set<int> seen{id};
    for (std::size_t i = 0; i < result.size(); ++i)
        if (const auto* node = findNode(tree, result[i]))
            for (int child : node->children)
                if (seen.insert(child).second && findNode(tree, child))
                    result.push_back(child);
    return result;
}

void detach(Node& parent, int child)
{
    auto& children = parent.children;
    children.erase(std::remove(children.begin(), children.end(), child), children.end());
}

void removeSelection(BehaviorTreeDocument& doc, View& view)
{
    finishEdit(doc, view);
    auto& tree = doc.data();
    const auto ids = subtree(tree, view.selected);
    const std::unordered_set<int> removed(ids.begin(), ids.end());
    if (removed.count(tree.rootId))
        return;
    Node* parent = parentOf(tree, view.selected);
    if (parent)
        detach(*parent, view.selected);
    view.selected = parent ? parent->id : tree.rootId;
    auto& nodes = tree.nodes;
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&](const Node& n) { return removed.count(n.id); }),
                nodes.end());
    doc.markDirty();
}

void duplicateSelection(BehaviorTreeDocument& doc, View& view)
{
    auto& tree = doc.data();
    const auto ids = subtree(tree, view.selected);
    const auto* parent = parentOf(tree, view.selected);
    const int parentId = parent ? parent->id : 0;
    if (tree.nodes.size() + ids.size() > kMaxAiTreeNodes ||
        (parentId == tree.rootId && parent->children.size() >= kMaxAiBranches))
    {
        view.feedback = "复制后将超过节点或根分支数量上限。";
        return;
    }
    finishEdit(doc, view);
    std::unordered_map<int, int> copies;
    const auto start = tree.nodes.size();
    for (int id : ids)
    {
        Node copy = *findNode(tree, id);
        copies[id] = copy.id = availableId(tree);
        copy.positioned = false;
        copy.x = copy.y = 0;
        tree.nodes.push_back(std::move(copy));
    }
    for (std::size_t i = start; i < tree.nodes.size(); ++i)
        for (auto& child : tree.nodes[i].children)
            child = copies.at(child);
    if (auto* owner = findNode(tree, parentId))
    {
        auto& children = owner->children;
        children.insert(std::find(children.begin(), children.end(), view.selected) + 1, copies.at(view.selected));
    }
    view.selected = copies.at(view.selected);
    view.focus = true;
    doc.markDirty();
}

void connect(BehaviorTreeDocument& doc, View& view, int from, int to)
{
    auto& tree = doc.data();
    auto* parent = findNode(tree, from);
    auto* child = findNode(tree, to);
    if (!parent || !child || parent == child || to == tree.rootId)
        return;
    auto* old = parentOf(tree, to);
    if (old == parent)
        return;
    const auto ids = subtree(tree, to);
    if (std::find(ids.begin(), ids.end(), from) != ids.end())
        view.feedback = "不能连接到自己的后代。";
    else if (!allowed(tree, *parent, child->kind))
        view.feedback = "此处不能连接该类型，请查看父节点的添加菜单。";
    else if (from == tree.rootId && parent->children.size() >= kMaxAiBranches)
        view.feedback = "根分支已达上限。";
    else
    {
        if (old)
            detach(*old, to);
        attach(tree, *parent, *child);
        view.selected = to;
        doc.markDirty();
    }
}

void drawAddMenu(BehaviorTreeDocument& doc, View& view, Node& parent)
{
    auto& tree = doc.data();
    if (tree.nodes.size() >= kMaxAiTreeNodes ||
        (parent.id == tree.rootId && parent.children.size() >= kMaxAiBranches))
    {
        ImGui::TextDisabled("节点或分支已达上限");
        return;
    }
    if (parent.id == tree.rootId)
    {
        if (ImGui::MenuItem("新分支  Sequence"))
            addNode(doc, view, parent, "Sequence");
        else if (ImGui::MenuItem("引用子树  SubTree"))
            addNode(doc, view, parent, "SubTree");
        return;
    }
    ImGui::TextDisabled("添加到 #%d", parent.id);
    for (const auto& info : kAiNodeDescriptors)
    {
        if (!allowed(tree, parent, info.name))
            continue;
        if (info.kind == AiNodeKind::Always || info.kind == AiNodeKind::EnterAlert || info.kind == AiNodeKind::Idle)
            ImGui::Separator();
        if (ImGui::MenuItem(label(info.name).c_str()))
        {
            addNode(doc, view, parent, info.name);
            return;
        }
    }
}

void drawToolbar(BehaviorTreeDocument& doc, View& view)
{
    ImGui::BeginDisabled(doc.isReadOnly());
    auto& tree = doc.data();
    auto* selected = findNode(tree, view.selected);
    auto* parent = selected && composite(*selected) ? selected : parentOf(tree, view.selected);
    if (!parent)
        parent = findNode(tree, tree.rootId);
    if (ImGui::Button("+ 添加"))
        ImGui::OpenPopup("AddNode");
    if (ImGui::BeginPopup("AddNode"))
    {
        if (parent)
            drawAddMenu(doc, view, *parent);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(view.selected == tree.rootId || !view.selected);
    if (ImGui::Button("复制"))
        duplicateSelection(doc, view);
    ImGui::SetItemTooltip("复制选中节点及其所有后代  Ctrl+D");
    ImGui::SameLine();
    if (ImGui::Button("删除"))
        removeSelection(doc, view);
    ImGui::SetItemTooltip("删除选中节点及其所有后代  Delete");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("自动布局"))
    {
        finishEdit(doc, view);
        const auto positions = layout(tree, false);
        for (auto& node : tree.nodes)
        {
            node.positioned = true;
            node.x = positions.at(node.id).x;
            node.y = positions.at(node.id).y;
        }
        doc.markDirty();
        view.fit = true;
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("按执行顺序重新排列全部节点并保存坐标，可撤销。");
    ImGui::SameLine();
    if (ImGui::Button("全览"))
    {
        view.fit = true;
        view.focus = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("定位"))
        view.focus = true;
    ImGui::SetItemTooltip("居中查看选中节点  F");
    if (ImGui::GetWindowWidth() - ImGui::GetItemRectMax().x + ImGui::GetWindowPos().x > ImGui::GetFontSize() * 5.0f)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("%.0f%%", view.camera.zoom * 100.0f);
    }
    if (!view.feedback.empty())
    {
        if (ImGui::SmallButton("关闭提示"))
            view.feedback.clear();
        ImGui::SameLine();
        ImGui::TextWrapped("%s", view.feedback.c_str());
    }
    if (!view.dragging)
        view.validation = doc.validate();
    if (!view.validation.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.45f, 0.35f, 1.0f));
        ImGui::TextWrapped("保存前请修正  %s", view.validation.c_str());
        ImGui::PopStyleColor();
    }
    else
        ImGui::TextDisabled("拖动节点移动  |  从右端圆点拖到子节点连线  |  中键平移  |  滚轮缩放");
}

const char* traceStatus(const View& view, const Node& node)
{
    // 展开时首分支沿用引用节点的 ID，不能将该分支状态当作整棵子树的状态。
    return node.kind == "SubTree" ? nullptr : view.trace.status(node.id);
}

ImU32 traceColor(std::string_view status)
{
    if (status == "success")
        return IM_COL32(115, 224, 140, 255);
    if (status == "failure")
        return IM_COL32(255, 110, 110, 255);
    if (status == "running")
        return IM_COL32(107, 184, 255, 255);
    return IM_COL32(166, 171, 181, 255);
}

std::string summary(const Node& node)
{
    std::string text = node.negate ? "非 · " : "";
    text += description(node.kind);
    if (node.kind == "SubTree")
        return text + " #" + std::to_string(node.treeId);
    const auto* info = descriptor(node.kind);
    if (info && info->parameter == AiNodeParameter::Percent)
        text += " " + std::to_string(node.value) + "%";
    if (info && info->parameter == AiNodeParameter::Action)
        text += std::string(" · ") + description(node.action);
    if (node.cooldownMs)
        text += "  " + std::to_string(node.cooldownMs) + " ms";
    return text;
}

ImVec2 screen(const SceneCanvasFrame& frame, ImVec2 pos)
{
    return sceneWorldToScreen(frame, {pos.x, -pos.y});
}

void frameNodes(View& view, const Positions& positions, ImVec2 size)
{
    if (positions.empty())
        return;
    auto& camera = view.camera;
    if (view.fit)
    {
        ImVec2 low = positions.begin()->second;
        ImVec2 high = low;
        for (const auto& [id, p] : positions)
        {
            low.x = std::min(low.x, p.x);
            low.y = std::min(low.y, p.y);
            high.x = std::max(high.x, p.x);
            high.y = std::max(high.y, p.y);
        }
        const float scale = std::min((size.x - 40) / (high.x - low.x + kWidth),
                                     (size.y - 40) / (high.y - low.y + kHeight));
        camera.zoom = std::clamp(scale, view.firstView ? 0.6f : kMinSceneCanvasZoom, 1.0f);
        camera.pan = {-(low.x + high.x + kWidth) * 0.5f * camera.zoom,
                      -(low.y + high.y + kHeight) * 0.5f * camera.zoom};
        if (view.firstView && scale < camera.zoom)
            camera.pan = {20.0f - size.x * 0.5f - low.x * camera.zoom, 22.0f - size.y * 0.5f - low.y * camera.zoom};
        view.firstView = view.fit = false;
    }
    if (view.focus && positions.count(view.selected))
    {
        const auto p = positions.at(view.selected);
        camera.zoom = std::max(camera.zoom, 0.85f);
        camera.pan = {-(p.x + kWidth * 0.5f) * camera.zoom, -(p.y + kHeight * 0.5f) * camera.zoom};
    }
    view.focus = false;
}

void drawNode(ImDrawList& draw, const Node& node, const View& view, ImVec2 p, bool hovered, int order)
{
    const float z = view.camera.zoom;
    const ImVec2 end(p.x + kWidth * z, p.y + kHeight * z);
    const bool selected = view.selected == node.id;
    const auto* status = traceStatus(view, node);
    const auto* info = descriptor(node.kind);
    const auto color = status ? traceColor(status)
                     : node.kind == "SubTree" ? IM_COL32(196, 157, 252, 255)
                     : !info ? IM_COL32(243, 108, 104, 255)
                     : info->maxChildren ? IM_COL32(112, 174, 234, 255)
                     : info->allowNegate ? IM_COL32(111, 203, 191, 255) : IM_COL32(240, 182, 105, 255);
    const float radius = 5.0f * z;
    const auto bg = selected ? IM_COL32(58, 63, 71, 255) : IM_COL32(40, 46, 55, 255);
    draw.AddRectFilled(p, end, bg, radius);
    draw.AddRectFilled(p, {end.x, p.y + 5 * z}, color, radius, ImDrawFlags_RoundCornersTop);
    draw.AddRect(p, end, status ? color : IM_COL32(95, 105, 116, 255), radius, 0, status ? 2.5f : 1.0f);
    if (selected || hovered)
        draw.AddRect({p.x - 3, p.y - 3}, {end.x + 3, end.y + 3}, selected ? kSelected : IM_COL32_WHITE,
                     radius + 2, 0, selected ? 2.0f : 1.0f);
    const float mid = (p.y + end.y) * 0.5f;
    if (order)
        draw.AddCircleFilled({p.x, mid}, std::max(3.0f, 4 * z), color);
    if (composite(node))
        draw.AddCircleFilled({end.x, mid}, std::max(5.0f, 6 * z), color);
    if (z < 0.26f)
        return;
    const std::string title = (order ? std::to_string(order) + ". " : "") + summary(node);
    const std::string suffix = node.kind == "SubTree" ? "Execution trace" : (status ? status : node.kind);
    const std::string detail = "#" + std::to_string(node.id) + "  " + suffix;
    if (!node.comment.empty())
        draw.AddCircleFilled({end.x - 9 * z, p.y + 13 * z}, 3.0f * z, kSelected);
    draw.PushClipRect({p.x + 5 * z, p.y}, {end.x - 6 * z, end.y}, true);
    draw.AddText(ImGui::GetFont(), std::max(9.0f, 17 * z), {p.x + 10 * z, p.y + 11 * z},
                 IM_COL32_WHITE, title.c_str());
    if (z >= 0.48f)
        draw.AddText(ImGui::GetFont(), std::max(9.0f, 13 * z), {p.x + 10 * z, p.y + 36 * z},
                     status ? color : IM_COL32(184, 196, 207, 255), detail.c_str());
    draw.PopClipRect();
}

void drawGraph(Tree& tree, View& view, const Positions& positions, const SceneCanvasFrame& frame, int hover)
{
    auto& draw = *ImGui::GetWindowDrawList();
    draw.PushClipRect(frame.canvasPos, frame.canvasEnd, true);
    draw.AddRectFilled(frame.canvasPos, frame.canvasEnd, IM_COL32(28, 31, 36, 255));
    drawSceneCanvasGrid(draw, frame);
    std::unordered_map<int, int> orders;
    const float z = frame.zoom;
    for (const auto& node : tree.nodes)
    {
        const ImVec2 p = screen(frame, positions.at(node.id));
        const ImVec2 out(p.x + kWidth * z, p.y + kHeight * 0.5f * z);
        int index = 0;
        for (int id : node.children)
        {
            orders[id] = ++index;
            if (!positions.count(id))
                continue;
            const ImVec2 q = screen(frame, positions.at(id));
            const bool active = view.selected == id || view.selected == node.id;
            const ImU32 color = active ? kSelected : IM_COL32(134, 149, 164, 215);
            const float thickness = active ? 2.0f : 1.4f;
            if (node.id != tree.rootId && q.x > out.x && std::abs(q.y - p.y) < kHeight * z)
            {
                // 同行子节点共用一条母线，避免长连线穿过前面的卡片。
                const float lane = std::min(p.y, q.y) - 16 * z;
                const float a = out.x + 15 * z;
                const float b = q.x - 12 * z;
                const ImVec2 line[] = {out, {a, out.y}, {a, lane}, {b, lane}, {b, q.y + kHeight * 0.5f * z},
                                       {q.x, q.y + kHeight * 0.5f * z}};
                draw.AddPolyline(line, 6, color, 0, thickness);
            }
            else
            {
                const ImVec2 in(q.x, q.y + kHeight * 0.5f * z);
                const float bend = std::max(16 * z, (in.x - out.x) * 0.55f);
                draw.AddBezierCubic(out, {out.x + bend, out.y}, {in.x - bend, in.y}, in, color, thickness);
            }
        }
        if (view.linkFrom == node.id)
            draw.AddLine(out, ImGui::GetIO().MousePos, kSelected, 2.0f);
    }
    for (const auto& node : tree.nodes)
    {
        const auto p = screen(frame, positions.at(node.id));
        if (p.x > frame.canvasEnd.x || p.y > frame.canvasEnd.y || p.x + kWidth * z < frame.canvasPos.x ||
            p.y + kHeight * z < frame.canvasPos.y)
            continue;
        drawNode(draw, node, view, p, hover == node.id, orders[node.id]);
    }
    draw.PopClipRect();
}

void drawCanvas(BehaviorTreeDocument& doc, View& view)
{
    auto& tree = doc.data();
    auto positions = layout(tree, true);
    const auto origin = ImGui::GetCursorScreenPos();
    auto size = ImGui::GetContentRegionAvail();
    size.x = std::max(1.0f, size.x);
    size.y = std::max(1.0f, size.y);
    frameNodes(view, positions, size);
    ImGui::InvisibleButton("TreeCanvasHit", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    const bool hovered = ImGui::IsItemHovered();
    SceneCanvasFrame frame{origin, {origin.x + size.x, origin.y + size.y}, size,
                           {origin.x + size.x * 0.5f, origin.y + size.y * 0.5f}, view.camera.pan, view.camera.zoom};
    const auto& io = ImGui::GetIO();
    handleSceneCanvasNavigation(io.MousePos, io.MouseWheel, io.MouseDelta, hovered,
                                ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0),
                                view.camera, frame);
    const auto world = sceneScreenToWorld(frame, io.MousePos);
    const ImVec2 mouse(world.x, -world.y);
    int hit = 0;
    bool output = false;
    if (hovered)
    {
        for (auto it = tree.nodes.rbegin(); it != tree.nodes.rend(); ++it)
        {
            const ImVec2 p = positions.at(it->id);
            const float x = mouse.x - p.x;
            const float y = mouse.y - p.y;
            const float r = std::max(9.0f, 9.0f / frame.zoom);
            output = composite(*it) && std::abs(x - kWidth) <= r && std::abs(y - kHeight * 0.5f) <= r;
            if (output || (x >= -r && x <= kWidth && y >= 0 && y <= kHeight))
            {
                hit = it->id;
                break;
            }
        }
    }
    if (hit && !view.dragging && !view.linkFrom)
    {
        ImGui::SetMouseCursor(output ? ImGuiMouseCursor_Hand : ImGuiMouseCursor_ResizeAll);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            const auto* node = findNode(tree, hit);
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 23.0f);
            ImGui::Text("#%d   %s", hit, label(node->kind).c_str());
            if (node->kind == "SubTree")
                ImGui::TextUnformatted(kSubTreeTraceHint);
            else if (const auto* status = traceStatus(view, *node))
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(traceColor(status)), "%s", status);
            if (!node->comment.empty())
                ImGui::TextUnformatted(node->comment.c_str());
            if (output)
                ImGui::TextUnformatted("拖到子节点，替换其原有父节点。");
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        finishEdit(doc, view);
        view.feedback.clear();
        view.selected = hit ? hit : tree.rootId;
        if (output && !doc.isReadOnly())
            view.linkFrom = hit;
        else if (hit && doc.beginEditTransaction())
        {
            view.dragging = hit;
            const auto p = positions.at(hit);
            view.grabOffset = {mouse.x - p.x, mouse.y - p.y};
        }
    }
    if ((view.linkFrom || view.dragging) && (doc.isReadOnly() || canRouteGestureCancel()))
    {
        if (view.dragging)
            doc.cancelEditTransaction();
        view.dragging = view.linkFrom = 0;
        positions = layout(tree, true);
    }
    if (view.dragging && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
    {
        auto* node = findNode(tree, view.dragging);
        const ImVec2 p(mouse.x - view.grabOffset.x, mouse.y - view.grabOffset.y);
        if (!node->positioned || p.x != node->x || p.y != node->y)
        {
            node->x = p.x;
            node->y = p.y;
            node->positioned = true;
            positions[node->id] = p;
            doc.markDirty();
        }
    }
    if ((view.linkFrom || view.dragging) && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        if (view.linkFrom && hit)
            connect(doc, view, view.linkFrom, hit);
        finishEdit(doc, view);
    }
    drawGraph(tree, view, positions, frame, hit);
    if (hovered && canRouteFocusedPanelShortcut() &&
        !view.linkFrom && !view.dragging && !io.KeyShift && !io.KeyAlt && !io.KeySuper && view.selected)
    {
        if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false))
            view.focus = true;
        if (!doc.isReadOnly() && view.selected != tree.rootId)
        {
            if (!io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Delete, false))
                removeSelection(doc, view);
            else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false))
                duplicateSelection(doc, view);
        }
    }
}

void drawChildren(BehaviorTreeDocument& doc, View& view, Node& node)
{
    ImGui::SeparatorText("执行顺序");
    auto& tree = doc.data();
    if (node.id == tree.rootId)
        ImGui::TextWrapped("从上到下尝试分支。展开子树后最多 %d 个分支。", int(kMaxAiBranches));
    else if (parentOf(tree, node.id) == findNode(tree, tree.rootId))
        ImGui::TextWrapped("先判断条件，再按需进入警戒，最后执行一个动作。概率判断须放在所有条件之后。");
    else
        ImGui::TextWrapped("条件组只接受条件或另一组条件。");
    auto& children = node.children;
    for (std::size_t i = 0; i < children.size(); ++i)
    {
        const int id = children[i];
        const auto* child = findNode(tree, id);
        ImGui::PushID(id);
        ImGui::BeginDisabled(i == 0);
        const bool up = ImGui::ArrowButton("Up", ImGuiDir_Up);
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(i + 1 == children.size());
        const bool down = ImGui::ArrowButton("Down", ImGuiDir_Down);
        ImGui::EndDisabled();
        ImGui::SameLine();
        const bool unlink = ImGui::Button("断开");
        ImGui::SetItemTooltip("保留节点，重新连线后才能保存。");
        ImGui::SameLine();
        const auto title = std::to_string(i + 1) + ". " + (child ? summary(*child) : "?") + "  #" + std::to_string(id);
        if (ImGui::Selectable(title.c_str(), false, 0, {0, ImGui::GetFrameHeight()}))
        {
            finishEdit(doc, view);
            view.selected = id;
            view.focus = true;
        }
        ImGui::PopID();
        if (up || down || unlink)
        {
            finishEdit(doc, view);
            if (unlink)
                detach(node, id);
            else
                std::swap(children[i], children[up ? i - 1 : i + 1]);
            doc.markDirty();
            break;
        }
    }
    if (ImGui::Button("+ 添加子节点"))
        ImGui::OpenPopup("AddChild");
    if (ImGui::BeginPopup("AddChild"))
    {
        drawAddMenu(doc, view, node);
        ImGui::EndPopup();
    }
}

void drawProperties(BehaviorTreeDocument& doc, View& view)
{
    auto& tree = doc.data();
    ImGui::SeparatorText("行为树");
    editField(doc, view, tree.name, [](std::string& s) { return ImGui::InputText("名称", &s); });
    editField(doc, view, tree.id, [](int& n) { return ImGui::InputInt("树 ID", &n, 0); });
    ImGui::SetItemTooltip("配置目录内的树 ID 必须唯一。修改后请同步检查所有引用。");
    ImGui::TextDisabled("节点 %zu / %d", tree.nodes.size(), int(kMaxAiTreeNodes));
    ImGui::SameLine();
    if (ImGui::SmallButton("定位根节点"))
    {
        finishEdit(doc, view);
        view.selected = tree.rootId;
        view.focus = true;
    }
    if (!view.validation.empty())
    {
        for (const auto& entry : tree.nodes)
        {
            if (entry.id == tree.rootId || parentOf(tree, entry.id))
                continue;
            ImGui::PushID(entry.id);
            const auto orphan = "定位未连接节点 #" + std::to_string(entry.id);
            if (ImGui::SmallButton(orphan.c_str()))
            {
                finishEdit(doc, view);
                view.selected = entry.id;
                view.focus = true;
            }
            ImGui::PopID();
        }
    }
    auto* node = findNode(tree, view.selected);
    if (!node)
        return;
    ImGui::SeparatorText("选中节点");
    ImGui::PushID(node->id);
    ImGui::Text("#%d  %s", node->id, node->kind.c_str());
    if (const auto* status = traceStatus(view, *node))
    {
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(traceColor(status)), "%s", status);
    }
    auto* parent = parentOf(tree, node->id);
    if (parent)
    {
        if (ImGui::SmallButton("定位父节点"))
        {
            finishEdit(doc, view);
            view.selected = parent->id;
            view.focus = true;
        }
        if (ImGui::BeginCombo("类型", label(node->kind).c_str()))
        {
            const auto option = [&](std::string_view kind) {
                if (!allowed(tree, *parent, kind))
                    return;
                const auto* info = descriptor(kind);
                if (!node->children.empty() && (!info || !info->maxChildren))
                    return;
                if (ImGui::Selectable(label(kind).c_str(), kind == node->kind) && kind != node->kind)
                {
                    finishEdit(doc, view);
                    setKind(*node, kind);
                    doc.markDirty();
                }
            };
            for (const auto& info : kAiNodeDescriptors)
                option(info.name);
            option("SubTree");
            ImGui::EndCombo();
        }
    }
    else if (node->id != tree.rootId)
        ImGui::TextWrapped("尚未连接。请从父节点右侧圆点拖到此节点。");
    const auto* info = descriptor(node->kind);
    if (node->kind == "SubTree")
    {
        editField(doc, view, node->treeId, [](int& n) { return ImGui::InputInt("目标树 ID", &n, 0); });
        ImGui::TextWrapped("仅可挂在根节点下。打包时，在此位置按原顺序展开目标树的全部根分支。");
        ImGui::TextWrapped("%s", kSubTreeTraceHint);
    }
    else if (info)
    {
        if (info->allowNegate)
            editField(doc, view, node->negate, [](bool& b) { return ImGui::Checkbox("条件取反", &b); });
        if (info->parameter == AiNodeParameter::Percent)
            editField(doc, view, node->value, [](int& n) {
                return ImGui::SliderInt("百分比", &n, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
            });
        if (info->parameter == AiNodeParameter::Action && ImGui::BeginCombo("上次动作", label(node->action).c_str()))
        {
            for (auto action : kAiActionNames)
                if (ImGui::Selectable(label(action).c_str(), node->action == action))
                {
                    finishEdit(doc, view);
                    node->action = action;
                    doc.markDirty();
                }
            ImGui::EndCombo();
        }
        if (info->allowCooldown)
        {
            editField(doc, view, node->cooldownMs, [](int& n) { return ImGui::InputInt("冷却 (ms)", &n, 0); });
            ImGui::SetItemTooltip("尝试动作时开始冷却，失败也计时。0 表示无冷却。");
        }
        if (info->kind == AiNodeKind::ChancePercent)
            ImGui::TextWrapped("随机值小于或等于阈值时通过。填 0 仍有可能通过。");
    }
    else
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.35f, 1.0f), "未知节点类型");
    ImGui::TextUnformatted("注释");
    editField(doc, view, node->comment, [](std::string& s) {
        return ImGui::InputTextMultiline("##Comment", &s, {-1, ImGui::GetTextLineHeight() * 3.5f});
    });
    if (composite(*node))
        drawChildren(doc, view, *node);
    ImGui::PopID();
}
}  // namespace

std::type_index BehaviorTreeDocumentEditor::documentType() const
{
    return typeid(BehaviorTreeDocument);
}

void BehaviorTreeDocumentEditor::pushDocumentId(DocumentId id)
{
    ImGui::PushID(std::to_string(id.value).c_str());
}

BehaviorTreeView* BehaviorTreeDocumentEditor::viewFor(BehaviorTreeDocument& document)
{
    const DocumentId id = document.documentId();
    if (!id)
        return nullptr;
    auto& view = m_views.try_emplace(id).first->second;
    if (!findNode(document.data(), view.selected))
        view.selected = document.data().rootId;
    if (view.revision != document.revision())
    {
        // 撤销、重做或重新载入已结束文档事务，旧手势不可再写回。
        view.dragging = view.linkFrom = 0;
        view.editingField = 0;
        view.feedback.clear();
        view.revision = document.revision();
    }
    return &view;
}

void BehaviorTreeDocumentEditor::finishInactiveEdits(EditorContext& context, IEditorDocument* active)
{
    for (auto it = m_views.begin(); it != m_views.end();)
    {
        auto* registeredDocument = context.documents().findById(it->first);
        if (!registeredDocument)
        {
            it = m_views.erase(it);
            continue;
        }
        if (registeredDocument != active)
            finishEdit(static_cast<BehaviorTreeDocument&>(*registeredDocument), it->second);
        ++it;
    }
}

void BehaviorTreeDocumentEditor::update(EditorContext& context, IEditorDocument& document, float)
{
    finishInactiveEdits(context, &document);
    auto& doc = static_cast<BehaviorTreeDocument&>(document);
    auto* view = viewFor(doc);
    if (view && view->editingField && ImGui::GetFrameCount() > view->editFrame + 1)
        finishEdit(doc, *view);
}

void BehaviorTreeDocumentEditor::onDeactivate(EditorContext& context)
{
    finishInactiveEdits(context, nullptr);
}

void BehaviorTreeDocumentEditor::onDocumentClosed(EditorContext& context, DocumentId documentId)
{
    const auto view = m_views.find(documentId);
    if (view == m_views.end())
        return;

    if (auto* registeredDocument = dynamic_cast<BehaviorTreeDocument*>(context.documents().findById(documentId)))
        finishEdit(*registeredDocument, view->second);
    m_views.erase(view);
}

void BehaviorTreeDocumentEditor::drawContent(EditorContext& context, IEditorDocument& document)
{
    auto& doc = static_cast<BehaviorTreeDocument&>(document);
    finishInactiveEdits(context, &doc);
    auto* session = viewFor(doc);
    if (!session)
        return;
    auto& view = *session;
    pushDocumentId(doc.documentId());
    drawToolbar(doc, view);
    view.trace.draw(doc.data().id);
    if (ImGui::BeginChild("TreeCanvas", {0, 0}, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        drawCanvas(doc, view);
    ImGui::EndChild();
    ImGui::PopID();
    view.revision = doc.revision();
}

void BehaviorTreeDocumentEditor::drawInspector(EditorContext& context, IEditorDocument& document)
{
    auto& doc = static_cast<BehaviorTreeDocument&>(document);
    finishInactiveEdits(context, &doc);
    auto* session = viewFor(doc);
    if (!session)
        return;
    auto& view = *session;
    pushDocumentId(doc.documentId());
    drawProperties(doc, view);
    ImGui::PopID();
    view.revision = doc.revision();
}
}  // namespace editor
