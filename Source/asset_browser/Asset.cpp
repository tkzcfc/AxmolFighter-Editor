#include "asset_browser/Asset.h"
#include "framework/documents/IEditorDocument.h"

#include "asset_browser/AssetScanContext.h"

#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <sstream>

namespace editor
{
namespace
{
constexpr const char* kIconFile = "\xef\x85\x9b";  // fa-file
}

Asset::Asset(AssetKind assetKind) : kind(assetKind) {}

bool Asset::isDirectory() const
{
    return false;
}

const char* Asset::icon(bool) const
{
    return kIconFile;
}

void Asset::drawTooltip() const
{
    ImGui::BeginTooltip();
    ImGui::TextUnformatted(displayName.c_str());
    ImGui::Separator();
    drawAssetBaseProperties(*this);
    ImGui::EndTooltip();
}

void Asset::drawPreview(EditorContext&, ImVec2) const
{
    if (sizeBytes > 0)
        ImGui::Text("Size: %s", formatAssetFileSize(sizeBytes).c_str());
    ImGui::Spacing();
    ImGui::TextDisabled("No preview available.");
}

void Asset::fillDragPayload(AssetDragPayload& payload) const
{
    payload.kind = kind;
    const std::string relative = IEditorDocument::pathText(relativePath);
    const std::string extension = assetLowerExtension(primaryFile);
    std::snprintf(payload.relativePath, sizeof(payload.relativePath), "%s", relative.c_str());
    std::snprintf(payload.extension, sizeof(payload.extension), "%s", extension.c_str());
}

bool Asset::canOpenDocument() const
{
    return false;
}

bool Asset::hiddenInMergedView() const
{
    return !isDirectory() && !origins.empty() && origins.front().path != absolutePath;
}

bool Asset::writable() const
{
    if (origins.empty())
        return !absolutePath.empty();
    return std::any_of(origins.begin(), origins.end(), [this](const AssetOrigin& origin) {
        return origin.path == absolutePath && origin.writable;
    });
}

std::string formatAssetFileSize(std::uintmax_t bytes)
{
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = kKiB * 1024.0;

    std::ostringstream stream;
    stream << std::fixed << std::setprecision(1);
    if (bytes >= static_cast<std::uintmax_t>(kMiB))
        stream << static_cast<double>(bytes) / kMiB << " MB";
    else if (bytes >= static_cast<std::uintmax_t>(kKiB))
        stream << static_cast<double>(bytes) / kKiB << " KB";
    else
        stream << bytes << " B";
    return stream.str();
}

void drawAssetBaseProperties(const Asset& asset)
{
    if (!asset.relativePath.empty())
        ImGui::Text("Path: %s", IEditorDocument::pathText(asset.relativePath).c_str());
    if (!asset.primaryFile.empty() && asset.primaryFile != asset.relativePath)
        ImGui::Text("File: %s", IEditorDocument::pathText(asset.primaryFile).c_str());
    if (asset.sizeBytes > 0)
        ImGui::Text("Size: %s", formatAssetFileSize(asset.sizeBytes).c_str());
    drawAssetTooltipOrigins(asset);
}

void drawAssetTooltipOrigins(const Asset& asset)
{
    // Auto-sized tooltips have no usable content width during their first layout pass.
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 32.0f);
    drawAssetOrigins(asset);
    ImGui::PopTextWrapPos();
}

void drawAssetOrigins(const Asset& asset)
{
    for (const AssetOrigin& origin : asset.origins)
    {
        const bool current = origin.path == asset.absolutePath;
        const bool hidden = !asset.isDirectory() && &origin != &asset.origins.front();
        ImGui::Text("%s%s  |  %s%s", current ? "> " : "", origin.mountId.c_str(),
                    origin.writable ? "Writable" : "Read-only", hidden ? "  |  Hidden" : "");
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", IEditorDocument::pathText(origin.path).c_str());
        ImGui::PopStyleColor();
    }
}

ImVec2 fitAssetPreviewSize(float sourceWidth, float sourceHeight, ImVec2 availableSize)
{
    if (sourceWidth <= 0.0f || sourceHeight <= 0.0f)
        return ImVec2(std::max(1.0f, availableSize.x), std::max(1.0f, availableSize.y));

    const float maxWidth = std::max(1.0f, availableSize.x);
    const float maxHeight = std::max(1.0f, availableSize.y);
    const float scale = std::min(maxWidth / sourceWidth, maxHeight / sourceHeight);
    return ImVec2(std::max(1.0f, sourceWidth * scale), std::max(1.0f, sourceHeight * scale));
}
}  // namespace editor
