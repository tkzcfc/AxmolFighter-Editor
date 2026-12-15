#include "modules/NpkExporterModule.h"

#include "core/EditorContext.h"
#include "core/EditorPreferencesService.h"
#include "core/ModalDialogService.h"
#include "framework/documents/IEditorDocument.h"
#include "framework/panels/PanelCatalog.h"
#include "modules/PanelVisibilityService.h"
#include "tools/DirectoryPicker.h"
#include "workspace/Workspace.h"

#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"

#include <filesystem>
#include <iterator>
#include <utility>

namespace editor
{
namespace
{

ImVec4 logColor(NpkExportLogLevel level)
{
    switch (level)
    {
    case NpkExportLogLevel::Warning:
        return ImVec4(1.0f, 0.78f, 0.28f, 1.0f);
    case NpkExportLogLevel::Error:
        return ImVec4(1.0f, 0.35f, 0.35f, 1.0f);
    default:
        return ImVec4(0.55f, 0.90f, 0.55f, 1.0f);
    }
}

const char* logPrefix(NpkExportLogLevel level)
{
    switch (level)
    {
    case NpkExportLogLevel::Warning:
        return "WARN";
    case NpkExportLogLevel::Error:
        return "ERROR";
    default:
        return "INFO";
    }
}

}  // namespace

void NpkExporterModule::onAttach(EditorContext& context)
{
    if (m_initialized)
        return;

    if (auto preferences = context.services().get<EditorPreferencesService>())
    {
        m_npkDirectory = preferences->npkExporterDirectory();
        m_outputRoot = preferences->npkExporterOutputRoot();
        m_imgFilter = preferences->npkExporterFilter();
    }
    if (m_whitelistPath.empty())
    {
        const std::filesystem::path candidate =
            context.settings().resolvedResourceRoot() / "npk_export_list.json";
        std::error_code error;
        if (std::filesystem::is_regular_file(candidate, error))
            m_whitelistPath = IEditorDocument::pathText(candidate.lexically_normal());
    }
    if (m_failedListPath.empty() && !workspace::current())
    {
        const std::filesystem::path candidate =
            context.settings().resolvedResourceRoot() / "npk_export_failed.json";
        m_failedListPath = IEditorDocument::pathText(candidate.lexically_normal());
    }
    m_initialized = true;
}

void NpkExporterModule::onDetach(EditorContext& context)
{
    savePreferences(context);
    m_service.shutdown();
    m_initialized = false;
}

void NpkExporterModule::onUpdate(EditorContext& context, float)
{
    if (!m_initialized)
        onAttach(context);

    std::vector<NpkExportLogEntry> newLogs;
    m_service.drainLogs(newLogs);
    m_logs.insert(m_logs.end(), std::make_move_iterator(newLogs.begin()), std::make_move_iterator(newLogs.end()));
    m_progress = m_service.progress();
}

void NpkExporterModule::savePreferences(EditorContext& context)
{
    if (auto preferences = context.services().get<EditorPreferencesService>())
    {
        preferences->setNpkExporterDirectory(m_npkDirectory);
        preferences->setNpkExporterOutputRoot(m_outputRoot);
        preferences->setNpkExporterFilter(m_imgFilter);
    }
}

void NpkExporterModule::addLocalLog(NpkExportLogLevel level, std::string text)
{
    m_logs.push_back({level, std::move(text)});
}

void NpkExporterModule::prepareExport(EditorContext& context, NpkExportRequest request)
{
    const auto snapshot = workspace::current();
    if (snapshot && !request.failedListPath.empty())
    {
        const auto key = snapshot->keyFor(request.failedListPath);
        const auto targets = snapshot->targets(key);
        if (targets.size() == 1)
            request.failedListPath = targets.front().path;
        else if (targets.size() > 1)
        {
            std::vector<ModalDialogService::Button> buttons;
            for (const auto& target : targets)
            {
                buttons.push_back({snapshot->mounts()[target.index].id,
                    [this, snapshot, request, target](EditorContext&) mutable {
                        if (snapshot != workspace::current() || !snapshot->canWrite(target.path))
                            addLocalLog(NpkExportLogLevel::Error, "The workspace target is no longer writable.");
                        else
                        {
                            request.failedListPath = target.path;
                            startExport(std::move(request));
                        }
                        return true;
                    }});
            }
            buttons.push_back({"Cancel", {}});
            context.services().get<ModalDialogService>()->open("npk.failed-target", "Choose failed-list mount",
                [key](EditorContext&) { ImGui::TextUnformatted(key.c_str()); }, std::move(buttons));
            return;
        }
    }
    startExport(std::move(request));
}

void NpkExporterModule::startExport(NpkExportRequest request)
{
    if (const auto snapshot = workspace::current())
    {
        for (const auto* path : {&request.outputRoot, &request.failedListPath})
        {
            if (path->empty())
                continue;
            if (!path->is_absolute() || (!snapshot->keyFor(*path).empty() && !snapshot->canWrite(*path)))
            {
                addLocalLog(NpkExportLogLevel::Error, "Choose an absolute output path outside read-only mounts.");
                return;
            }
        }
    }
    if (!m_service.start(std::move(request)))
        addLocalLog(NpkExportLogLevel::Error, "Failed to start NPK export or scan.");
}

void NpkExporterModule::onImGuiRender(EditorContext& context)
{
    auto visibility = context.services().get<PanelVisibilityService>();
    if (visibility && !visibility->isOpen(panel_id::NpkExporter))
        return;

    ImGui::SetNextWindowSize(ImVec2(760.0f, 560.0f), ImGuiCond_FirstUseEver);
    bool open = true;
    if (!ImGui::Begin(panel_id::NpkExporter, &open))
    {
        ImGui::End();
        if (!open && visibility)
            visibility->close(panel_id::NpkExporter);
        return;
    }

    const bool running = m_progress.running;
    ImGui::BeginDisabled(running);

    ImGui::TextUnformatted("NPK directory");
    ImGui::PushID("NpkDirectory");
    ImGui::InputText("##Path", &m_npkDirectory);
    ImGui::SameLine();
    if (ImGui::Button("Browse...") )
    {
        std::filesystem::path selected;
        if (pickDirectory(selected))
            m_npkDirectory = IEditorDocument::pathText(selected);
    }
    ImGui::PopID();

    ImGui::TextUnformatted("Output root");
    ImGui::PushID("OutputRoot");
    ImGui::InputText("##Path", &m_outputRoot);
    ImGui::SameLine();
    if (ImGui::Button("Browse..."))
    {
        std::filesystem::path selected;
        if (pickDirectory(selected))
            m_outputRoot = IEditorDocument::pathText(selected);
    }
    ImGui::PopID();

    ImGui::InputText("IMG path filter (case-sensitive)", &m_imgFilter);

    ImGui::TextUnformatted("Resource list file (optional whitelist)");
    ImGui::PushID("WhitelistPath");
    ImGui::InputText("##Whitelist", &m_whitelistPath);
    ImGui::SameLine();
    if (ImGui::Button("Detect"))
    {
        const std::filesystem::path candidate =
            context.settings().resolvedResourceRoot() / "npk_export_list.json";
        std::error_code error;
        if (std::filesystem::is_regular_file(candidate, error))
            m_whitelistPath = IEditorDocument::pathText(candidate.lexically_normal());
        else
            addLocalLog(NpkExportLogLevel::Warning,
                        "Whitelist not found: " + IEditorDocument::pathText(candidate.lexically_normal()));
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear"))
        m_whitelistPath.clear();
    ImGui::PopID();
    ImGui::TextDisabled("Empty = export all IMGs. Non-empty = exact match on NPK index names.");

    ImGui::TextUnformatted("Failed IMG list output (JSON)");
    ImGui::PushID("FailedListPath");
    ImGui::InputText("##FailedList", &m_failedListPath);
    ImGui::SameLine();
    if (ImGui::Button("Default##Failed"))
    {
        const std::filesystem::path candidate =
            context.settings().resolvedResourceRoot() / "npk_export_failed.json";
        m_failedListPath = IEditorDocument::pathText(candidate.lexically_normal());
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear##Failed"))
        m_failedListPath.clear();
    ImGui::SameLine();
    if (ImGui::Button("Scan All NPKs##Failed"))
    {
        std::error_code error;
        if (m_npkDirectory.empty() ||
            !std::filesystem::is_directory(std::filesystem::u8path(m_npkDirectory), error))
        {
            addLocalLog(NpkExportLogLevel::Error, "NPK directory does not exist.");
        }
        else if (m_failedListPath.empty())
        {
            addLocalLog(NpkExportLogLevel::Error, "Failed-list path is empty.");
        }
        else
        {
            savePreferences(context);
            m_logs.clear();
            m_progress = {};
            NpkExportRequest request;
            request.npkDirectory = std::filesystem::u8path(m_npkDirectory);
            request.failedListPath = std::filesystem::u8path(m_failedListPath);
            request.scanFailedOnly = true;
            request.mergeFailedList = false;
            prepareExport(context, std::move(request));
        }
    }
    ImGui::PopID();
    ImGui::TextDisabled(
        "Empty = do not write on export. Scan All NPKs = validate every IMG and overwrite this JSON.");
    ImGui::Checkbox("Overwrite existing PNG/.vf files", &m_overwriteExisting);
    ImGui::TextDisabled("Unchecked (default) = skip outputs that already exist (PNG and .vf checked separately).");
    ImGui::EndDisabled();

    if (!running)
    {
        if (ImGui::Button("Export"))
        {
            std::error_code error;
            if (m_npkDirectory.empty() ||
                !std::filesystem::is_directory(std::filesystem::u8path(m_npkDirectory), error))
            {
                addLocalLog(NpkExportLogLevel::Error, "NPK directory does not exist.");
            }
            else if (m_outputRoot.empty())
            {
                addLocalLog(NpkExportLogLevel::Error, "Output root is empty.");
            }
            else if (!m_whitelistPath.empty() &&
                     !std::filesystem::is_regular_file(std::filesystem::u8path(m_whitelistPath), error))
            {
                addLocalLog(NpkExportLogLevel::Error, "Whitelist file does not exist.");
            }
            else
            {
                savePreferences(context);
                m_logs.clear();
                m_progress = {};
                NpkExportRequest request;
                request.npkDirectory = std::filesystem::u8path(m_npkDirectory);
                request.outputRoot = std::filesystem::u8path(m_outputRoot);
                request.imgFilter = m_imgFilter;
                request.overwriteExisting = m_overwriteExisting;
                if (!m_whitelistPath.empty())
                    request.whitelistPath = std::filesystem::u8path(m_whitelistPath);
                if (!m_failedListPath.empty())
                    request.failedListPath = std::filesystem::u8path(m_failedListPath);
                prepareExport(context, std::move(request));
            }
        }
    }
    else if (ImGui::Button("Cancel"))
    {
        m_service.cancel();
    }

    ImGui::SameLine();
    ImGui::TextDisabled("%s", m_progress.phase.empty() ? "Idle" : m_progress.phase.c_str());

    const float fraction = m_progress.totalFrames == 0
                               ? (running ? -1.0f : 0.0f)
                               : static_cast<float>(m_progress.completedFrames) /
                                     static_cast<float>(m_progress.totalFrames);
    ImGui::ProgressBar(fraction, ImVec2(-1.0f, 0.0f));
    ImGui::TextDisabled("Frames: %zu / %zu", m_progress.completedFrames, m_progress.totalFrames);

    ImGui::Separator();
    if (ImGui::BeginChild("NpkExporterLog", ImVec2(0.0f, 0.0f), true,
                          ImGuiWindowFlags_HorizontalScrollbar))
    {
        for (const auto& entry : m_logs)
        {
            const ImVec4 color = logColor(entry.level);
            ImGui::TextColored(color, "[%s] %s", logPrefix(entry.level), entry.text.c_str());
        }
        if (running && !m_logs.empty())
            ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();

    ImGui::End();
    if (!open && visibility)
    {
        if (running)
            m_service.cancel();
        visibility->close(panel_id::NpkExporter);
    }
}

}  // namespace editor
