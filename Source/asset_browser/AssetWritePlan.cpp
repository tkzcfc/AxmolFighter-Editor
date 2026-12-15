#include "asset_browser/AssetWritePlan.h"

#include "3rd/vfs/Path.h"
#include "framework/documents/IEditorDocument.h"

#include <algorithm>
#include <string_view>
#include <system_error>

namespace editor
{
namespace fs = std::filesystem;

void AssetWritePlan::begin(const fs::path& logicalDirectory, std::optional<std::size_t> mount, const fs::path& source)
{
    m_snapshot  = workspace::current();
    m_directory = logicalDirectory;
    m_source    = source;
    m_selected.reset();
    m_destinations.clear();
    if (!m_snapshot)
        return;

    const auto key = "/" + IEditorDocument::pathText(m_directory);
    for (std::size_t index = 0; index < m_snapshot->mounts().size(); ++index)
    {
        const auto& candidate = m_snapshot->mounts()[index];
        std::string_view relative;
        if (candidate.writable && (!mount || *mount == index) && vfs::Path::isUnder(key, candidate.point, relative))
            m_destinations.push_back(index);
    }
    if (!m_destinations.empty())
        m_selected = m_destinations.front();
}

const std::vector<std::size_t>& AssetWritePlan::destinations() const
{
    return m_destinations;
}
const workspace::Mount& AssetWritePlan::destination(std::size_t index) const
{
    return m_snapshot->mounts().at(index);
}
bool AssetWritePlan::selected(std::size_t index) const
{
    return m_selected == index;
}
void AssetWritePlan::select(std::size_t index)
{
    if (std::find(m_destinations.begin(), m_destinations.end(), index) != m_destinations.end())
        m_selected = index;
}
const fs::path& AssetWritePlan::source() const
{
    return m_source;
}

bool AssetWritePlan::validateSource(std::string& message) const
{
    if (m_snapshot != workspace::current())
    {
        message = "The workspace has changed. Reopen this dialog.";
        return false;
    }
    if (!m_source.empty())
    {
        std::error_code error;
        if ((m_snapshot && !m_snapshot->canWrite(m_source)) || !fs::is_regular_file(m_source, error))
        {
            message = "The source is read-only or no longer available.";
            return false;
        }
    }
    return true;
}

bool AssetWritePlan::prepareTarget(const fs::path& root,
                                   const fs::path& fileName,
                                   bool unique,
                                   fs::path& target,
                                   std::string& message) const
{
    if (!validateSource(message))
        return false;
    fs::path candidate = fileName;
    for (unsigned int suffix = 1;; ++suffix)
    {
        const auto logical = m_directory / candidate;
        const auto key     = "/" + IEditorDocument::pathText(logical);
        std::error_code error;
        const bool exists = m_snapshot ? !m_snapshot->sources(key).empty() : fs::exists(root / logical, error);
        if (error)
        {
            message = "Cannot check the destination: " + error.message();
            return false;
        }
        if (!exists)
        {
            if (!m_snapshot)
            {
                target = root / logical;
                return true;
            }
            for (const auto& option : m_snapshot->targets(key))
            {
                if (selected(option.index) && m_snapshot->canWrite(option.path))
                {
                    // The logical directory may only exist in a different mount.
                    fs::create_directories(option.path.parent_path(), error);
                    if (error)
                    {
                        message = "Cannot create the destination folder: " + error.message();
                        return false;
                    }
                    target = option.path;
                    return true;
                }
            }
            message = "The selected mount cannot create this file.";
            return false;
        }
        if (!unique)
        {
            message = "Target file already exists.";
            return false;
        }
        candidate = fileName.stem();
        candidate += " " + std::to_string(suffix);
        candidate += fileName.extension();
    }
}
}  // namespace editor
