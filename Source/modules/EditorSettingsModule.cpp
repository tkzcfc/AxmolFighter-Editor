#include "modules/EditorSettingsModule.h"

#include "core/EditorContext.h"
#include "core/EditorPreferencesService.h"
#include "core/WorkspaceService.h"
#include "framework/documents/DocumentCloseService.h"
#include "framework/panels/PanelCatalog.h"
#include "modules/PanelVisibilityService.h"
#include "tools/DirectoryPicker.h"
#include "workspace/Workspace.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include "platform/FileUtils.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <utility>

namespace editor
{
namespace
{
std::filesystem::path workspaceProject()
{
    const auto active = workspace::current();
    return active ? active->project() : std::filesystem::u8path(EDITOR_WORKSPACE_FILE);
}

std::string directoryText(const std::filesystem::path& directory)
{
    const auto utf8 = directory.generic_u8string();
    return {utf8.begin(), utf8.end()};
}

std::string normalizedPathString(const std::string& path)
{
    if (path.empty())
        return {};
    return std::filesystem::path(path).lexically_normal().generic_string();
}

std::string lowercaseAscii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

bool hasSupportedFontExtension(const std::string& path)
{
    const std::string extension = lowercaseAscii(std::filesystem::path(path).extension().generic_string());
    return extension == ".ttf" || extension == ".ttc" || extension == ".otf";
}

bool fontFileExists(const std::string& path)
{
    if (path.empty())
        return false;
    if (ax::FileUtils* fileUtils = ax::FileUtils::getInstance())
        return fileUtils->isFileExist(path);

    std::error_code error;
    return std::filesystem::exists(path, error) && std::filesystem::is_regular_file(path, error);
}

bool editColor(const char* label, SceneColor& color)
{
    float data[4] = {color.r, color.g, color.b, color.a};
    if (!ImGui::ColorEdit4(label, data))
        return false;
    color = {data[0], data[1], data[2], data[3]};
    return true;
}
}

void EditorSettingsModule::onAttach(EditorContext&) {}

void EditorSettingsModule::onDetach(EditorContext&) {}

void EditorSettingsModule::onUpdate(EditorContext&, float) {}

void EditorSettingsModule::setMounts(const workspace::Workspace& source)
{
    m_mounts.clear();
    for (const auto& mount : source.mounts())
        m_mounts.push_back({mount.id, directoryText(mount.directory), mount.point, mount.writable});
    m_scrollToNewMount = false;
    m_workspaceError->clear();
}

void EditorSettingsModule::resetToProject()
{
    m_workspaceError->clear();
    if (const auto project = workspace::Workspace::load(workspaceProject(), false, *m_workspaceError))
    {
        setMounts(*project);
        m_workspaceChanged = true;
    }
}

void EditorSettingsModule::requestWorkspaceApply(EditorContext& context)
{
    m_workspaceError->clear();
    std::vector<workspace::Mount> mounts;
    mounts.reserve(m_mounts.size());
    for (const auto& draft : m_mounts)
    {
        auto directory = std::filesystem::u8path(draft.directory);
        if (!directory.is_absolute())
        {
            *m_workspaceError = "Mount " + std::to_string(mounts.size() + 1) + " needs an absolute directory path.";
            return;
        }
        mounts.push_back({draft.id, std::move(directory), draft.point, draft.writable});
    }
    auto candidate = workspace::Workspace::create(workspaceProject(), std::move(mounts), *m_workspaceError);
    if (!candidate)
        return;

    auto closeService = context.services().get<DocumentCloseService>();
    auto workspaceService = context.services().get<WorkspaceService>();
    if (!closeService || !workspaceService)
    {
        *m_workspaceError = !closeService ? "Document close service is not available."
                                         : "Workspace service is not available.";
        return;
    }
    if (closeService->hasRequest())
    {
        *m_workspaceError = "Finish the pending document action before applying the workspace.";
        return;
    }

    closeService->request(context.documents(), DocumentIntent::ApplyWorkspace, DocumentRegistry::npos,
                          [&context, workspaceService, candidate, error = m_workspaceError] {
                              if (!workspaceService->apply(context, candidate, *error) && error->empty())
                                  *error = "Failed to apply workspace.";
                          });
}

bool EditorSettingsModule::drawMountList()
{
    bool changed = false;
    std::size_t source = m_mounts.size();
    std::size_t destination = m_mounts.size();
    if (m_mounts.empty())
        ImGui::TextWrapped("Add a mount or reset to the project mounts.");

    for (std::size_t i = 0; i < m_mounts.size(); ++i)
    {
        auto& mount = m_mounts[i];
        ImGui::PushID(static_cast<int>(i));
        if (i != 0)
            ImGui::Separator();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("#%zu", i + 1);
        ImGui::SameLine();
        ImGui::BeginDisabled(i == 0);
        const bool up = ImGui::ArrowButton("up", ImGuiDir_Up);
        ImGui::SetItemTooltip("Raise priority");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(i + 1 == m_mounts.size());
        const bool down = ImGui::ArrowButton("down", ImGuiDir_Down);
        ImGui::SetItemTooltip("Lower priority");
        ImGui::EndDisabled();
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Writable", &mount.writable);
        ImGui::SameLine();
        const bool remove = ImGui::Button("Remove");
        if (up || down || remove)
        {
            source = i;
            if (!remove)
                destination = up ? i - 1 : i + 1;
        }

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("ID");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.32f);
        changed |= ImGui::InputTextWithHint("##id", "Unique ID", &mount.id);
        ImGui::SameLine();
        ImGui::TextUnformatted("Mount point");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1.0f);
        changed |= ImGui::InputTextWithHint("##point", "/", &mount.point);

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Directory");
        ImGui::SameLine();
#if defined(_WIN32)
        const float browseWidth = ImGui::CalcTextSize("Browse...").x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SetNextItemWidth(-browseWidth - ImGui::GetStyle().ItemSpacing.x);
#else
        ImGui::SetNextItemWidth(-1.0f);
#endif
        changed |= ImGui::InputTextWithHint("##directory", "Absolute directory path", &mount.directory);
#if defined(_WIN32)
        ImGui::SameLine();
        if (ImGui::Button("Browse..."))
        {
            std::filesystem::path selected;
            if (pickDirectory(selected))
            {
                mount.directory = directoryText(selected);
                changed = true;
            }
        }
#endif
        if (m_scrollToNewMount && i + 1 == m_mounts.size())
        {
            ImGui::SetScrollHereY(1.0f);
            m_scrollToNewMount = false;
        }
        ImGui::PopID();
    }

    if (source == m_mounts.size())
        return changed;
    if (destination == m_mounts.size())
        m_mounts.erase(m_mounts.begin() + source);
    else
        std::swap(m_mounts[source], m_mounts[destination]);
    return true;
}

void EditorSettingsModule::drawWorkspace(EditorContext& context)
{
    const auto active = workspace::current();
    if (active && active != m_workspaceSnapshot.lock())
    {
        m_workspaceSnapshot = active;
        setMounts(*active);
        m_workspaceChanged = false;
    }

    ImGui::TextUnformatted("Workspace");
    ImGui::Separator();
    ImGui::TextWrapped("Mounts are searched from top to bottom. The first match wins.");
    const float footerHeight = ImGui::GetFrameHeightWithSpacing() + 2.0f * ImGui::GetTextLineHeightWithSpacing();
    const float listHeight = std::max(4.0f * ImGui::GetFrameHeightWithSpacing(),
                                      ImGui::GetContentRegionAvail().y - footerHeight);
    if (ImGui::BeginChild("Mounts", ImVec2(0.0f, listHeight), true) && drawMountList())
    {
        m_workspaceChanged = true;
        m_workspaceError->clear();
    }
    ImGui::EndChild();

    if (ImGui::Button("Add Mount"))
    {
        m_mounts.push_back({{}, {}, "/", false});
        m_scrollToNewMount = true;
        m_workspaceChanged = true;
        m_workspaceError->clear();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset to Project"))
        resetToProject();
    ImGui::SetItemTooltip("Load the mounts from Workspace.json. Click Apply to save them locally.");
    ImGui::SameLine();
    ImGui::BeginDisabled(!m_workspaceChanged || !active);
    if (ImGui::Button("Revert"))
    {
        setMounts(*active);
        m_workspaceChanged = false;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!m_workspaceChanged);
    if (ImGui::Button("Apply"))
        requestWorkspaceApply(context);
    ImGui::EndDisabled();

    if (!m_workspaceError->empty())
    {
        ImGui::PushTextWrapPos();
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.35f, 1.0f), "%s", m_workspaceError->c_str());
        ImGui::PopTextWrapPos();
    }
    else if (m_workspaceChanged)
        ImGui::TextWrapped("Apply saves these mounts locally and closes all open documents.");
    else if (active)
        ImGui::TextWrapped("Project: %s", directoryText(active->project()).c_str());
}

void EditorSettingsModule::onImGuiRender(EditorContext& context)
{
    auto visibility = context.services().get<PanelVisibilityService>();
    if (visibility && !visibility->isOpen(panel_id::EditorSettings))
        return;

    ImGui::SetNextWindowSize(ImVec2(760.0f, 520.0f), ImGuiCond_FirstUseEver);
    bool open = true;
    if (!ImGui::Begin(panel_id::EditorSettings, &open))
    {
        ImGui::End();
        if (!open && visibility)
            visibility->close(panel_id::EditorSettings);
        return;
    }

    if (auto preferences = context.services().get<EditorPreferencesService>())
    {
        if (!m_editorFontInitialized)
        {
            m_editorFontPathInput = preferences->editorFontPath();
            m_editorFontSizeInput = preferences->editorFontSize();
            m_editorFontInitialized = true;
        }
        if (!m_sceneDefaultsInitialized)
        {
            m_objectNoteColor = preferences->objectNoteColor();
            m_objectNoteFontSizeInput = preferences->objectNoteFontSize();
            m_objectNoteOutlineEnabledInput = preferences->objectNoteOutlineEnabled();
            m_objectNoteOutlineColor = preferences->objectNoteOutlineColor();
            m_objectNoteOutlineSizeInput = preferences->objectNoteOutlineSize();
            m_shapeFillColor = preferences->shapeFillColor();
            m_shapeStrokeColor = preferences->shapeStrokeColor();
            m_sceneDefaultsInitialized = true;
        }

        constexpr float kCategoryWidth = 160.0f;
        if (ImGui::BeginChild("SettingsCategories", ImVec2(kCategoryWidth, 0.0f), true))
        {
            if (ImGui::Selectable("Workspace", m_selectedCategory == Category::Workspace))
                m_selectedCategory = Category::Workspace;
            if (ImGui::Selectable("Editor", m_selectedCategory == Category::Editor))
                m_selectedCategory = Category::Editor;
            if (ImGui::Selectable("Content View", m_selectedCategory == Category::ContentView))
                m_selectedCategory = Category::ContentView;
            if (ImGui::Selectable("Scene Defaults", m_selectedCategory == Category::SceneDefaults))
                m_selectedCategory = Category::SceneDefaults;
        }
        ImGui::EndChild();
        ImGui::SameLine();

        if (ImGui::BeginChild("SettingsContent", ImVec2(0.0f, 0.0f), false))
        {
            if (m_selectedCategory == Category::Workspace)
            {
                drawWorkspace(context);
            }
            else if (m_selectedCategory == Category::Editor)
            {
                ImGui::TextUnformatted("Editor");
                ImGui::Separator();
                ImGui::InputText("Default Font", &m_editorFontPathInput);
                ImGui::InputFloat("Default Font Size", &m_editorFontSizeInput, 1.0f, 2.0f, "%.1f");
                if (ImGui::Button("Save Font Settings"))
                {
                    const std::string requestedFontPath = normalizedPathString(m_editorFontPathInput);
                    if (!hasSupportedFontExtension(requestedFontPath))
                    {
                        m_editorStatusMessage = "Font must be a .ttf, .ttc, or .otf file.";
                    }
                    else if (!fontFileExists(requestedFontPath))
                    {
                        m_editorStatusMessage = "Font file does not exist.";
                    }
                    else
                    {
                        preferences->setEditorFontPath(requestedFontPath);
                        preferences->setEditorFontSize(m_editorFontSizeInput);
                        m_editorFontPathInput = preferences->editorFontPath();
                        m_editorFontSizeInput = preferences->editorFontSize();
                        m_editorStatusMessage = "Font settings saved. Restart editor to apply.";
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Reset Font to Default"))
                {
                    preferences->clearEditorFontPath();
                    preferences->clearEditorFontSize();
                    m_editorFontPathInput = preferences->editorFontPath();
                    m_editorFontSizeInput = preferences->editorFontSize();
                    m_editorStatusMessage = "Font settings reset. Restart editor to apply.";
                }
                if (!m_editorStatusMessage.empty())
                    ImGui::TextDisabled("%s", m_editorStatusMessage.c_str());
            }
            else if (m_selectedCategory == Category::ContentView)
            {
                ImGui::TextUnformatted("Content View");
                ImGui::Separator();
                bool showRootBounds = preferences->showRootBounds();
                if (ImGui::Checkbox("Show Root Bounds", &showRootBounds))
                {
                    preferences->setShowRootBounds(showRootBounds);
                    m_contentViewStatusMessage = "Content view settings saved.";
                }

                SceneColor color = preferences->rootBoundsColor();
                if (editColor("Root Bounds Color", color))
                {
                    preferences->setRootBoundsColor(color);
                    m_contentViewStatusMessage = "Content view settings saved.";
                }
                if (!m_contentViewStatusMessage.empty())
                    ImGui::TextDisabled("%s", m_contentViewStatusMessage.c_str());
            }
            else
            {
                ImGui::TextUnformatted("Scene Defaults");
                ImGui::Separator();
                ImGui::TextUnformatted("Object Note");
                ImGui::InputFloat("Note Font Size", &m_objectNoteFontSizeInput, 1.0f, 2.0f, "%.1f");
                editColor("Note Color", m_objectNoteColor);
                ImGui::Checkbox("Note Outline", &m_objectNoteOutlineEnabledInput);
                editColor("Note Outline Color", m_objectNoteOutlineColor);
                ImGui::InputFloat("Note Outline Size", &m_objectNoteOutlineSizeInput, 0.5f, 1.0f, "%.1f");
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextUnformatted("Shape");
                editColor("Fill Color", m_shapeFillColor);
                editColor("Stroke Color", m_shapeStrokeColor);

                if (ImGui::Button("Save Scene Defaults"))
                {
                    preferences->setObjectNoteColor(m_objectNoteColor);
                    preferences->setObjectNoteFontSize(m_objectNoteFontSizeInput);
                    preferences->setObjectNoteOutlineEnabled(m_objectNoteOutlineEnabledInput);
                    preferences->setObjectNoteOutlineColor(m_objectNoteOutlineColor);
                    preferences->setObjectNoteOutlineSize(m_objectNoteOutlineSizeInput);
                    preferences->setShapeFillColor(m_shapeFillColor);
                    preferences->setShapeStrokeColor(m_shapeStrokeColor);
                    m_objectNoteColor = preferences->objectNoteColor();
                    m_objectNoteFontSizeInput = preferences->objectNoteFontSize();
                    m_objectNoteOutlineEnabledInput = preferences->objectNoteOutlineEnabled();
                    m_objectNoteOutlineColor = preferences->objectNoteOutlineColor();
                    m_objectNoteOutlineSizeInput = preferences->objectNoteOutlineSize();
                    m_shapeFillColor = preferences->shapeFillColor();
                    m_shapeStrokeColor = preferences->shapeStrokeColor();
                    m_sceneDefaultsStatusMessage = "Scene defaults saved. New Object nodes and shapes will use these values.";
                }
                ImGui::SameLine();
                if (ImGui::Button("Reset Scene Defaults"))
                {
                    preferences->clearObjectNoteColor();
                    preferences->clearObjectNoteFontSize();
                    preferences->clearObjectNoteOutlineEnabled();
                    preferences->clearObjectNoteOutlineColor();
                    preferences->clearObjectNoteOutlineSize();
                    preferences->clearShapeFillColor();
                    preferences->clearShapeStrokeColor();
                    m_objectNoteColor = preferences->objectNoteColor();
                    m_objectNoteFontSizeInput = preferences->objectNoteFontSize();
                    m_objectNoteOutlineEnabledInput = preferences->objectNoteOutlineEnabled();
                    m_objectNoteOutlineColor = preferences->objectNoteOutlineColor();
                    m_objectNoteOutlineSizeInput = preferences->objectNoteOutlineSize();
                    m_shapeFillColor = preferences->shapeFillColor();
                    m_shapeStrokeColor = preferences->shapeStrokeColor();
                    m_sceneDefaultsStatusMessage = "Scene defaults reset. New Object nodes and shapes will use default values.";
                }
                if (!m_sceneDefaultsStatusMessage.empty())
                    ImGui::TextDisabled("%s", m_sceneDefaultsStatusMessage.c_str());
            }
        }
        ImGui::EndChild();
    }
    else
    {
        ImGui::TextDisabled("Editor preferences service is not available.");
    }

    ImGui::End();
    if (!open && visibility)
        visibility->close(panel_id::EditorSettings);
}
}  // namespace editor
