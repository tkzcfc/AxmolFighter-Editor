#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace editor
{
class DocumentRegistry;

// IDs are registry-local; zero is unassigned and assigned values are not reused by that registry.
struct DocumentId
{
    std::uint64_t value = 0;

    explicit constexpr operator bool() const { return value != 0; }
    friend constexpr bool operator==(DocumentId, DocumentId) = default;
};

class IEditorDocument
{
public:
    IEditorDocument() = default;
    // Identity belongs to a registry entry, not copied document data.
    IEditorDocument(const IEditorDocument&) noexcept : m_documentId{} {}
    IEditorDocument& operator=(const IEditorDocument&) noexcept { return *this; }
    virtual ~IEditorDocument() = default;

    DocumentId documentId() const { return m_documentId; }

    static std::string pathText(const std::filesystem::path& physical)
    {
        const auto utf8 = physical.generic_u8string();
        return {utf8.begin(), utf8.end()};
    }

    virtual bool open(const std::filesystem::path& path) = 0;
    virtual bool save()                                  = 0;
    virtual bool isDirty() const                         = 0;
    virtual bool isReadOnly() const { return false; }
    virtual std::string getDisplayName() const           = 0;
    virtual const std::filesystem::path& path() const    = 0;
    virtual std::string lastError() const                = 0;
    virtual bool canUndo() const { return false; }
    virtual bool undo() { return false; }
    virtual bool canRedo() const { return false; }
    virtual bool redo() { return false; }

private:
    friend class DocumentRegistry;

    DocumentId m_documentId;
};
}  // namespace editor
