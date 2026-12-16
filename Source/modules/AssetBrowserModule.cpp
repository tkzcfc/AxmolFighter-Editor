#include "modules/AssetBrowserModule.h"

#include "asset_browser/Asset.h"
#include "asset_browser/AssetBrowserService.h"
#include "asset_browser/AssetFileTypeRegistry.h"
#include "asset_browser/AssetScanContext.h"
#include "asset_browser/AssetSelectionService.h"
#include "core/EditorContext.h"
#include "core/EditorPreferencesService.h"
#include "core/FileRecycleBin.h"
#include "core/ModalDialogService.h"
#include "core/ProjectSettings.h"
#include "framework/documents/IEditorDocument.h"
#include "framework/panels/PanelCatalog.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include "platform/PlatformConfig.h"
#include "ui/EditorIcons.h"

#include <algorithm>
#include <memory>
#include <system_error>
#include <utility>

namespace editor
{
namespace
{
std::string layerFileNameWithExtension(std::string fileName)
{
    if (fileName.empty())
        fileName = "NewLayer.layer";

    const auto path = std::filesystem::u8path(fileName);
    if (assetLowerExtension(path) != ".layer")
        fileName += ".layer";
    return fileName;
}

bool containsPathSeparator(const std::string& value)
{
    return value.find('/') != std::string::npos || value.find('\\') != std::string::npos;
}

ImFont* iconFont()
{
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    if (!atlas || atlas->Fonts.Size == 0)
        return nullptr;

    for (ImFont* font : atlas->Fonts)
    {
        if (font && font->IsGlyphInFont(0xf07b) && font->IsGlyphInFont(0xf1c5))
            return font;
    }
    return nullptr;
}

std::string mountLabel(const workspace::Mount& mount)
{
    return mount.id + "   " + mount.point + (mount.writable ? "   Writable" : "   Read-only");
}

std::string assetLabel(const Asset& asset)
{
    std::string label = asset.displayName;
    if (asset.origins.empty())
        return label;
    if (asset.mergedDirectory)
        return label + "   [Merged]";
    if (asset.hiddenInMergedView())
        label += "   [Hidden]";
    else if (!asset.isDirectory() && asset.origins.size() > 1)
        label += "   [" + std::to_string(asset.origins.size() - 1) + " hidden]";
    return label;
}
}  // namespace

AssetBrowserModule::AssetBrowserModule() : PanelModule(panel_id::Assets) {}

void AssetBrowserModule::drawContent(EditorContext& context)
{
    auto browser = context.services().get<AssetBrowserService>();
    if (!browser)
    {
        ImGui::TextDisabled("Asset browser service is not available.");
        return;
    }

    drawBrowser(context, *browser);
}

void AssetBrowserModule::drawMountView(EditorContext& context, AssetBrowserService& browser)
{
    const auto snapshot = workspace::current();
    const auto current = browser.mountView();
    auto next = current;
    const std::string label = current ? mountLabel(snapshot->mounts()[*current]) : "All mounts (merged)";
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##AssetMount", label.c_str()))
    {
        if (ImGui::Selectable("All mounts (merged)", !current))
            next.reset();
        ImGui::Separator();
        for (std::size_t i = 0; i < snapshot->mounts().size(); ++i)
        {
            const auto& mount = snapshot->mounts()[i];
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(mountLabel(mount).c_str(), current == i))
                next = i;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", IEditorDocument::pathText(mount.directory).c_str());
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (next != current)
    {
        context.services().get<AssetSelectionService>()->clearSelection();
        browser.setMountView(assetRoot(context), next);
    }
}

void AssetBrowserModule::drawBrowser(EditorContext& context, AssetBrowserService& browser)
{
    const auto snapshot = workspace::current();
    if (snapshot)
        drawMountView(context, browser);
    std::string currentRoot = snapshot ? IEditorDocument::pathText(snapshot->project()) : context.settings().resourceRoot();
    if (const auto mount = browser.mountView())
        currentRoot += "#" + snapshot->mounts()[*mount].id;
    if (!m_stateLoaded || m_loadedRoot != currentRoot)
    {
        m_stateLoaded = true;
        m_loadedRoot  = currentRoot;
        m_rootOpen    = true;
        m_openAssets.clear();
        if (auto prefs = context.services().get<EditorPreferencesService>())
        {
            const AssetBrowserEntry entry = prefs->assetBrowserEntry(currentRoot);
            m_rootOpen                    = entry.rootOpen;
            m_openAssets                  = {entry.openPaths.begin(), entry.openPaths.end()};
        }
    }

    const std::filesystem::path root = assetRoot(context);
    if (!browser.rootExists(root))
    {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.35f, 1.0f), "Content root does not exist.");
        ImGui::TextWrapped("%s", IEditorDocument::pathText(root).c_str());
        return;
    }

    if (m_pendingRefresh)
    {
        browser.refresh(root, &m_statusMessage);
        m_pendingRefresh = false;
    }
    const Asset& rootAsset = browser.rootAsset(root);
    if (!snapshot)
        ImGui::TextDisabled("%s", IEditorDocument::pathText(root).c_str());
    if (browser.isScanning() || rootAsset.name.empty())
    {
        ImGui::TextWrapped("%s", browser.statusMessage().c_str());
        if (!browser.isScanning() && ImGui::Button("Refresh"))
            m_pendingRefresh = true;
        return;
    }
    ImGui::Separator();

    if (ImGui::BeginChild("AssetTree", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_HorizontalScrollbar))
    {
        m_visibleAssetPaths.clear();
        if (m_rootOpen)
        {
            for (const std::unique_ptr<Asset>& child : rootAsset.children)
            {
                if (child)
                    collectVisibleAssetPaths(*child);
            }
        }
        ImGui::PushID("ContentRoot");
        if (drawDisclosureTriangle(m_rootOpen))
        {
            m_rootOpen = !m_rootOpen;
            saveState(context);
        }
        ImGui::SameLine(0.0f, 2.0f);
        drawIcon(rootAsset.icon(m_rootOpen));
        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
        if (drawAssetSelectable(rootAsset, false) && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            m_rootOpen = !m_rootOpen;
            saveState(context);
        }
        if (ImGui::IsItemHovered())
            rootAsset.drawTooltip();

        drawAssetContextMenu(context, browser, "ContentRootContextMenu", rootAsset.relativePath, true);
        ImGui::PopID();

        if (m_rootOpen)
        {
            ImGui::Indent(18.0f);
            for (const std::unique_ptr<Asset>& child : rootAsset.children)
            {
                if (child)
                    drawAssetNode(context, browser, *child);
            }
            ImGui::Unindent(18.0f);
        }
    }
    ImGui::EndChild();
}

void AssetBrowserModule::drawAssetNode(EditorContext& context, AssetBrowserService& browser, const Asset& asset)
{
    const std::string key = IEditorDocument::pathText(asset.relativePath);
    ImGui::PushID(key.c_str());

    const bool expandable = asset.isDirectory() || !asset.children.empty();
    bool open             = m_openAssets.find(key) != m_openAssets.end();
    if (expandable)
    {
        if (drawDisclosureTriangle(open))
        {
            if (open)
                m_openAssets.erase(key);
            else
                m_openAssets.insert(key);
            open = !open;
            saveState(context);
        }
        ImGui::SameLine(0.0f, 2.0f);
    }
    else
    {
        ImGui::Indent(ImGui::GetFrameHeight() + 2.0f);
    }

    drawIcon(asset.icon(open));
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);

    const auto selection = context.services().get<AssetSelectionService>();
    const bool selected  = selection && selection->isSelected(asset.relativePath);
    const bool activated = drawAssetSelectable(asset, selected);
    if (activated)
    {
        if (selection)
        {
            const ImGuiIO& io = ImGui::GetIO();
            if (io.KeyShift)
                selection->selectRange(asset.relativePath, m_visibleAssetPaths);
            else if (io.KeyCtrl)
                selection->toggleAsset(asset.relativePath);
            else
                selection->selectAsset(asset.relativePath);
        }

        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            if (asset.canOpenDocument())
                openAsset(context, asset);
            else if (expandable)
            {
                if (open)
                    m_openAssets.erase(key);
                else
                    m_openAssets.insert(key);
                open = !open;
                saveState(context);
            }
        }
    }

    const bool realFile = asset.kind != AssetKind::SpriteFrame;
    const std::filesystem::path createTargetDirectory =
        asset.isDirectory() ? asset.relativePath : asset.relativePath.parent_path();
    drawAssetContextMenu(context, browser, "AssetContextMenu", createTargetDirectory, realFile, &asset);
    if (!asset.hiddenInMergedView() && ImGui::BeginDragDropSource())
    {
        const bool dragSelection =
            selection && selection->isSelected(asset.relativePath) && selection->selectedAssetPaths().size() > 1;
        if (dragSelection)
        {
            AssetDragPayloadBatch batch;
            for (const std::filesystem::path& selectedPath : selection->selectedAssetPaths())
            {
                if (batch.count >= kMaxAssetDragBatchItems)
                    break;
                if (const Asset* selectedAsset = browser.findAsset(selectedPath);
                    selectedAsset && !selectedAsset->hiddenInMergedView())
                    selectedAsset->fillDragPayload(batch.items[batch.count++]);
            }
            ImGui::SetDragDropPayload(kAssetDragBatchPayloadType, &batch, sizeof(batch));
            ImGui::Text("%u assets", batch.count);
            if (selection->selectedAssetPaths().size() > kMaxAssetDragBatchItems)
                ImGui::TextDisabled("First %zu items", kMaxAssetDragBatchItems);
        }
        else
        {
            AssetDragPayload payload;
            asset.fillDragPayload(payload);
            ImGui::SetDragDropPayload(kAssetDragPayloadType, &payload, sizeof(payload));
            ImGui::TextUnformatted(asset.displayName.c_str());
            ImGui::TextDisabled("%s", IEditorDocument::pathText(asset.relativePath).c_str());
        }
        ImGui::EndDragDropSource();
    }

    if (ImGui::IsItemHovered())
    {
        m_statusMessage = IEditorDocument::pathText(asset.relativePath);
        asset.drawTooltip();
    }

    if (expandable && open)
    {
        ImGui::Indent(18.0f);
        for (const std::unique_ptr<Asset>& child : asset.children)
        {
            if (child)
                drawAssetNode(context, browser, *child);
        }
        ImGui::Unindent(18.0f);
    }

    if (!expandable)
        ImGui::Unindent(ImGui::GetFrameHeight() + 2.0f);
    ImGui::PopID();
}

void AssetBrowserModule::collectVisibleAssetPaths(const Asset& asset)
{
    m_visibleAssetPaths.push_back(asset.relativePath.lexically_normal());
    const std::string key = IEditorDocument::pathText(asset.relativePath);
    if (m_openAssets.find(key) == m_openAssets.end())
        return;
    for (const std::unique_ptr<Asset>& child : asset.children)
    {
        if (child)
            collectVisibleAssetPaths(*child);
    }
}

void AssetBrowserModule::drawAssetContextMenu(EditorContext& context,
                                              AssetBrowserService& browser,
                                              const char* popupId,
                                              const std::filesystem::path& targetDirectory,
                                              bool allowCreate,
                                              const Asset* asset)
{
    if (!ImGui::BeginPopupContextItem(popupId))
        return;

    const bool isLayerFile = asset && asset->kind == AssetKind::Layer;
    if (isLayerFile)
    {
        ImGui::BeginDisabled(!asset->writable());
        if (ImGui::MenuItem("Duplicate..."))
            requestDuplicateLayer(context, *asset);
        if (ImGui::MenuItem("Rename..."))
            requestRenameLayer(context, *asset);
        if (ImGui::MenuItem("Delete..."))
            requestDeleteLayer(context, *asset);
        ImGui::EndDisabled();
        ImGui::Separator();
    }

    if (ImGui::MenuItem("Refresh"))
    {
        m_pendingRefresh = true;
        ImGui::CloseCurrentPopup();
    }

    if (allowCreate)
    {
        ImGui::Separator();
        AssetWritePlan plan;
        plan.begin(targetDirectory, browser.mountView());
        if (ImGui::BeginMenu("Create", !workspace::current() || !plan.destinations().empty()))
        {
            for (const AssetFileTypeDescriptor* type : AssetFileTypeRegistry::instance().creatableTypes())
            {
                if (type && type->creation && ImGui::MenuItem(type->creation->menuLabel.c_str()))
                    requestCreateAsset(context, *type, targetDirectory);
            }
            ImGui::EndMenu();
        }
    }
    ImGui::EndPopup();
}

void AssetBrowserModule::requestCreateAsset(EditorContext& context,
                                            const AssetFileTypeDescriptor& type,
                                            const std::filesystem::path& targetDirectory)
{
    auto modal = context.services().get<ModalDialogService>();
    if (!modal || !type.creation)
        return;

    m_createTargetDirectory = targetDirectory.lexically_normal();
    if (m_createTargetDirectory == ".")
        m_createTargetDirectory.clear();
    m_createAssetKind = type.kind;
    m_createAssetName = type.creation->defaultFileName;
    m_writePlan.begin(m_createTargetDirectory, context.services().get<AssetBrowserService>()->mountView());

    modal->open(type.creation->modalId, type.creation->modalTitle, [this](EditorContext& context) {
        ImGui::Text("Directory: %s",
                    m_createTargetDirectory.empty() ? "Content" : IEditorDocument::pathText(m_createTargetDirectory).c_str());
        ImGui::InputText("File Name", &m_createAssetName);
        drawDestinations();
        drawModalMessage(context);
    }, {{"Create", [this](EditorContext& context) { return createAssetFile(context); }}, {"Cancel", [](EditorContext&) {
        return true;
    }}});
}

void AssetBrowserModule::drawDestinations()
{
    const auto& choices = m_writePlan.destinations();
    if (choices.empty())
        return;
    ImGui::Separator();
    ImGui::TextDisabled("Save to");
    for (const auto index : choices)
    {
        const auto& mount = m_writePlan.destination(index);
        ImGui::PushID(static_cast<int>(index));
        if (choices.size() == 1)
            ImGui::TextUnformatted(mount.id.c_str());
        else if (ImGui::RadioButton(mount.id.c_str(), m_writePlan.selected(index)))
            m_writePlan.select(index);
        ImGui::SameLine();
        ImGui::TextDisabled("%s", IEditorDocument::pathText(mount.directory).c_str());
        ImGui::PopID();
    }
}

void AssetBrowserModule::requestDuplicateLayer(EditorContext& context, const Asset& asset)
{
    auto modal = context.services().get<ModalDialogService>();
    if (!modal)
        return;

    m_duplicateSourceRelativePath = asset.relativePath.lexically_normal();
    m_writePlan.begin(m_duplicateSourceRelativePath.parent_path(),
                      context.services().get<AssetBrowserService>()->mountView(), asset.absolutePath);
    m_duplicateLayerName          = nextDuplicateLayerFileName(asset.absolutePath);

    modal->open("asset.duplicate-layer", "Duplicate Layer File",
                [this](EditorContext& context) {
        ImGui::Text("Source: %s", IEditorDocument::pathText(m_duplicateSourceRelativePath).c_str());
        ImGui::InputText("New File Name", &m_duplicateLayerName);
        drawDestinations();
        drawModalMessage(context);
    },
                {{"Duplicate", [this](EditorContext& context) { return duplicateLayerFile(context); }},
                 {"Cancel", [](EditorContext&) { return true; }}});
}

void AssetBrowserModule::requestRenameLayer(EditorContext& context, const Asset& asset)
{
    auto modal = context.services().get<ModalDialogService>();
    if (!modal)
        return;

    m_renameSourceRelativePath = asset.relativePath.lexically_normal();
    m_writePlan.begin(m_renameSourceRelativePath.parent_path(), std::nullopt, asset.absolutePath);
    m_renameLayerName          = IEditorDocument::pathText(asset.relativePath.filename());

    modal->open("asset.rename-layer", "Rename Layer File", [this](EditorContext& context) {
        ImGui::Text("Source: %s", IEditorDocument::pathText(m_renameSourceRelativePath).c_str());
        ImGui::InputText("New File Name", &m_renameLayerName);
        drawModalMessage(context);
    }, {{"Rename", [this](EditorContext& context) { return renameLayerFile(context); }}, {"Cancel", [](EditorContext&) {
        return true;
    }}});
}

void AssetBrowserModule::requestDeleteLayer(EditorContext& context, const Asset& asset)
{
    auto modal = context.services().get<ModalDialogService>();
    if (!modal)
        return;

    m_deleteSourceRelativePath = asset.relativePath.lexically_normal();
    m_writePlan.begin(m_deleteSourceRelativePath.parent_path(), std::nullopt, asset.absolutePath);

    modal->open("asset.delete-layer", "Delete Layer File", [this](EditorContext& context) {
        ImGui::Text("Delete layer file?");
        ImGui::TextWrapped("%s", IEditorDocument::pathText(m_deleteSourceRelativePath).c_str());
#if AX_TARGET_PLATFORM == AX_PLATFORM_WIN32
        ImGui::TextDisabled("The file will be moved to the recycle bin.");
#else
        ImGui::TextDisabled("The file will be deleted permanently.");
#endif
        drawModalMessage(context);
    }, {{"Delete", [this](EditorContext& context) { return deleteLayerFile(context); }}, {"Cancel", [](EditorContext&) {
        return true;
    }}});
}

bool AssetBrowserModule::createAssetFile(EditorContext& context)
{
    const AssetFileTypeRegistry& registry = AssetFileTypeRegistry::instance();
    const AssetFileTypeDescriptor* type   = registry.findByKind(m_createAssetKind);
    if (!type || !type->creation || !type->creation->createDefaultFile)
    {
        setModalMessage(context, "Asset type cannot be created.");
        return false;
    }

    std::filesystem::path fileName;
    std::string message;
    if (!registry.resolveCreateFileName(*type, m_createAssetName, fileName, message))
    {
        setModalMessage(context, message);
        return false;
    }

    std::filesystem::path path;
    if (!m_writePlan.prepareTarget(assetRoot(context), fileName, true, path, message) ||
        !registry.createDefaultFile(type->kind, path, message))
    {
        setModalMessage(context, message);
        return false;
    }

    if (type->creation->openAfterCreate)
    {
        std::unique_ptr<IEditorDocument> document = registry.createDocument(type->kind);
        if (!document || !document->open(path))
        {
            setModalMessage(context, document ? document->lastError() : "No document editor registered.");
            return false;
        }
        context.documents().openOrActivate(std::move(document));
    }

    if (!m_createTargetDirectory.empty())
        m_openAssets.insert(IEditorDocument::pathText(m_createTargetDirectory));
    m_statusMessage  = "Created " + IEditorDocument::pathText(m_createTargetDirectory / path.filename());
    m_pendingRefresh = true;
    return true;
}

bool AssetBrowserModule::duplicateLayerFile(EditorContext& context)
{
    const auto& source = m_writePlan.source();
    std::filesystem::path fileName;
    std::string message;
    if (!resolveLayerFileName(m_duplicateLayerName, fileName, message))
    {
        setModalMessage(context, message);
        return false;
    }

    std::filesystem::path target;
    if (!m_writePlan.prepareTarget(assetRoot(context), fileName, false, target, message))
    {
        setModalMessage(context, message);
        return false;
    }

    std::error_code error;
    if (!std::filesystem::copy_file(source, target, std::filesystem::copy_options::none, error))
    {
        setModalMessage(context, "Failed to duplicate layer file: " + error.message());
        return false;
    }

    const std::filesystem::path relativeDirectory = m_duplicateSourceRelativePath.parent_path();
    if (!relativeDirectory.empty())
        m_openAssets.insert(IEditorDocument::pathText(relativeDirectory));
    m_statusMessage  = "Duplicated " + IEditorDocument::pathText(relativeDirectory / fileName);
    m_pendingRefresh = true;
    return true;
}

bool AssetBrowserModule::renameLayerFile(EditorContext& context)
{
    const auto& source = m_writePlan.source();
    std::string message;
    if (!m_writePlan.validateSource(message))
    {
        setModalMessage(context, message);
        return false;
    }
    if (context.documents().findByPath(source))
    {
        setModalMessage(context, "Close the layer file before renaming it.");
        return false;
    }

    std::filesystem::path fileName;
    if (!resolveLayerFileName(m_renameLayerName, fileName, message))
    {
        setModalMessage(context, message);
        return false;
    }

    const std::filesystem::path target = (source.parent_path() / fileName).lexically_normal();
    if (source == target)
    {
        setModalMessage(context, "New file name is the same as the current name.");
        return false;
    }
    const auto snapshot = workspace::current();
    if (snapshot && !snapshot->canWrite(target))
    {
        setModalMessage(context, "The new file name is unavailable in the source mount.");
        return false;
    }
    if (std::filesystem::exists(target))
    {
        setModalMessage(context, "Target file already exists.");
        return false;
    }

    std::error_code error;
    std::filesystem::rename(source, target, error);
    if (error)
    {
        setModalMessage(context, "Failed to rename layer file: " + error.message());
        return false;
    }

    const std::filesystem::path relativeDirectory = m_renameSourceRelativePath.parent_path();
    if (!relativeDirectory.empty())
        m_openAssets.insert(IEditorDocument::pathText(relativeDirectory));
    m_statusMessage  = "Renamed to " + IEditorDocument::pathText(relativeDirectory / fileName);
    m_pendingRefresh = true;
    return true;
}

bool AssetBrowserModule::deleteLayerFile(EditorContext& context)
{
    const auto& source = m_writePlan.source();
    std::string message;
    if (!m_writePlan.validateSource(message))
    {
        setModalMessage(context, message);
        return false;
    }
    if (context.documents().findByPath(source))
    {
        setModalMessage(context, "Close the layer file before deleting it.");
        return false;
    }

    if (!deletePathWithPlatformTrash(source, message))
    {
        setModalMessage(context, message);
        return false;
    }

    const std::filesystem::path relativeDirectory = m_deleteSourceRelativePath.parent_path();
    if (!relativeDirectory.empty())
        m_openAssets.insert(IEditorDocument::pathText(relativeDirectory));
    m_statusMessage  = "Deleted " + IEditorDocument::pathText(m_deleteSourceRelativePath);
    m_pendingRefresh = true;
    return true;
}

void AssetBrowserModule::openAsset(EditorContext& context, const Asset& asset)
{
    auto document = AssetFileTypeRegistry::instance().createDocument(asset.kind);
    if (!document)
    {
        m_statusMessage = "No editor registered for " + asset.displayName;
        return;
    }

    if (!document->open(asset.absolutePath))
    {
        m_statusMessage = document->lastError();
        if (asset.kind == AssetKind::BehaviorTree)
        {
            auto modal = context.services().get<ModalDialogService>();
            modal->open("asset.open-error", "Cannot Open Document",
                        [name = asset.displayName, error = m_statusMessage](EditorContext&) {
                            ImGui::TextUnformatted(name.c_str());
                            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
                            ImGui::TextWrapped("%s", error.c_str());
                            ImGui::PopTextWrapPos();
                        },
                        {{"Close", [](EditorContext&) { return true; }}});
        }
        return;
    }

    bool activatedExisting = false;
    context.documents().openOrActivate(std::move(document), &activatedExisting);
    m_statusMessage = activatedExisting ? "Activated existing document." : "Opened " + asset.displayName;
}

bool AssetBrowserModule::drawAssetSelectable(const Asset& asset, bool selected) const
{
    const std::string label = assetLabel(asset) + "###Asset";
    if (asset.origins.empty() || asset.mergedDirectory)
        return ImGui::Selectable(label.c_str(), selected, ImGuiSelectableFlags_AllowDoubleClick);

    const float fontSize   = ImGui::GetFontSize();
    const float iconOffset = ImGui::CalcTextSize(label.c_str(), nullptr, true).x + ImGui::GetStyle().ItemInnerSpacing.x;
    const float iconX      = ImGui::GetCursorScreenPos().x + iconOffset;
    const ImVec2 size(std::max(ImGui::GetContentRegionAvail().x, iconOffset + fontSize), 0.0f);
    const bool activated = ImGui::Selectable(label.c_str(), selected, ImGuiSelectableFlags_AllowDoubleClick, size);
    if (ImGui::IsItemVisible())
    {
        const bool writable = asset.writable();
        const float iconY   = (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y - fontSize) * 0.5f;
        const ImU32 color   = writable ? ImGui::GetColorU32(ImVec4(0.42f, 0.78f, 0.53f, 1.0f))
                                       : ImGui::GetColorU32(ImGuiCol_TextDisabled);
        // Keep the selectable as the last item for tooltips, context menus and drag sources.
        ImGui::GetWindowDrawList()->AddText(editorIconFont(), fontSize, ImVec2(iconX, iconY), color,
                                            writable ? kEditorIconPencil : kEditorIconLock);
    }
    return activated;
}

void AssetBrowserModule::drawIcon(const char* icon) const
{
    if (ImFont* font = iconFont())
    {
        ImGui::PushFont(font, 0.0f);
        ImGui::TextUnformatted(icon);
        ImGui::PopFont();
        return;
    }

    ImGui::TextUnformatted(icon);
}

bool AssetBrowserModule::drawDisclosureTriangle(bool open) const
{
    const float frameHeight = ImGui::GetFrameHeight();
    const ImVec2 size(frameHeight, frameHeight);
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 max(min.x + size.x, min.y + size.y);

    const bool clicked   = ImGui::InvisibleButton("##toggle", size);
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    if (drawList)
    {
        const ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
        const float radius = frameHeight * 0.22f;
        const ImU32 color  = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
        if (open)
        {
            drawList->AddTriangleFilled(ImVec2(center.x - radius, center.y - radius * 0.45f),
                                        ImVec2(center.x + radius, center.y - radius * 0.45f),
                                        ImVec2(center.x, center.y + radius * 0.65f), color);
        }
        else
        {
            drawList->AddTriangleFilled(ImVec2(center.x - radius * 0.45f, center.y - radius),
                                        ImVec2(center.x - radius * 0.45f, center.y + radius),
                                        ImVec2(center.x + radius * 0.65f, center.y), color);
        }
    }
    return clicked;
}

void AssetBrowserModule::drawModalMessage(EditorContext& context) const
{
    auto modal = context.services().get<ModalDialogService>();
    if (modal && !modal->message().empty())
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.35f, 1.0f), "%s", modal->message().c_str());
}

void AssetBrowserModule::setModalMessage(EditorContext& context, std::string message) const
{
    auto modal = context.services().get<ModalDialogService>();
    if (modal)
        modal->setMessage(std::move(message));
}

std::string AssetBrowserModule::nextDuplicateLayerFileName(const std::filesystem::path& sourcePath) const
{
    const std::filesystem::path directory = sourcePath.parent_path();
    const std::string stem                = IEditorDocument::pathText(sourcePath.stem());
    const std::string extension = sourcePath.extension().empty() ? ".layer" : IEditorDocument::pathText(sourcePath.extension());

    int suffix = 1;
    std::filesystem::path candidate;
    std::string candidateName;
    do
    {
        candidateName = stem + "_" + std::to_string(suffix++) + extension;
        candidate     = directory / std::filesystem::u8path(candidateName);
    } while (std::filesystem::exists(candidate));
    return candidateName;
}

bool AssetBrowserModule::resolveLayerFileName(const std::string& requestedName,
                                              std::filesystem::path& fileName,
                                              std::string& message) const
{
    message.clear();
    if (requestedName.empty())
    {
        message = "File name is required.";
        return false;
    }
    if (containsPathSeparator(requestedName))
    {
        message = "File name cannot contain path separators.";
        return false;
    }

    fileName = std::filesystem::u8path(layerFileNameWithExtension(requestedName)).filename();
    if (fileName.empty() || fileName == "." || fileName == ".." || fileName.stem().empty())
    {
        message = "File name is invalid.";
        return false;
    }
    return true;
}

std::filesystem::path AssetBrowserModule::assetRoot(EditorContext& context) const
{
    return context.settings().resolvedResourceRoot();
}

void AssetBrowserModule::saveState(EditorContext& context)
{
    auto prefs = context.services().get<EditorPreferencesService>();
    if (!prefs || m_loadedRoot.empty())
        return;
    AssetBrowserEntry entry;
    entry.rootOpen = m_rootOpen;
    entry.openPaths.assign(m_openAssets.begin(), m_openAssets.end());
    prefs->setAssetBrowserEntry(m_loadedRoot, entry);
}
}  // namespace editor
