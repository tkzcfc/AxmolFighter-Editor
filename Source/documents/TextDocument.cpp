#include "documents/TextDocument.h"

#include "infrastructure/filesystem/AtomicFile.h"

#include <fstream>
#include <limits>
#include <system_error>

namespace editor
{
bool TextDocument::open(const std::filesystem::path& path)
{
    m_lastError.clear();
    std::ifstream file(path, std::ios::binary);
    if (!file)
    {
        m_lastError = "Failed to open text file: " + pathText(path);
        return false;
    }

    // An empty file is valid, but a directory or a short read must not discard edits.
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    std::string content;
    if (ec || size > content.max_size() || size > (std::numeric_limits<std::streamsize>::max)())
    {
        m_lastError = "Failed to determine text file size: " + pathText(path);
        return false;
    }
    content.resize(static_cast<std::size_t>(size));
    if (!file.read(content.data(), static_cast<std::streamsize>(size)) ||
        file.peek() != std::char_traits<char>::eof() || file.bad())
    {
        m_lastError = "Failed to read text file: " + pathText(path);
        return false;
    }
    m_content.swap(content);
    m_path = path.lexically_normal();
    m_dirty = false;
    return true;
}

bool TextDocument::save()
{
    if (!requireWritable(m_path, m_lastError))
        return false;
    m_lastError.clear();
    if (m_path.empty())
    {
        m_lastError = "Text document path is empty.";
        return false;
    }

    if (!publishFile(m_path, m_content, PublishMode::Replace, m_lastError))
        return false;

    m_dirty = false;
    return true;
}

bool TextDocument::isDirty() const
{
    return m_dirty;
}

std::string TextDocument::getDisplayName() const
{
    return m_path.empty() ? "Untitled" : pathText(m_path.filename());
}

const std::filesystem::path& TextDocument::path() const
{
    return m_path;
}

std::string TextDocument::lastError() const
{
    return m_lastError;
}

std::string& TextDocument::content()
{
    return m_content;
}

const std::string& TextDocument::content() const
{
    return m_content;
}

void TextDocument::markDirty()
{
    if (isReadOnly())
        return;
    m_dirty = true;
}
}  // namespace editor
