#pragma once

#include "core/IService.h"
#include "documents/DocumentRegistry.h"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>

namespace editor
{
enum class DocumentIntent
{
    Close,
    Reload,
    Exit,
    Restart
};

enum class UnsavedChoice
{
    Save,
    Discard,
    Cancel
};

class DocumentCloseService final : public IService
{
public:
    void request(DocumentRegistry& registry, DocumentIntent intent, std::size_t index,
                 std::function<void()> onConfirmed = {});
    bool hasRequest() const;
    DocumentIntent intent() const;
    bool needsConfirmation(DocumentRegistry& registry) const;
    std::string targetName(DocumentRegistry& registry) const;
    bool resolve(DocumentRegistry& registry, UnsavedChoice choice);
    const std::string& message() const;
    void clearRequest();

private:
    std::size_t targetIndex(const DocumentRegistry& registry) const;

    bool m_pending = false;
    DocumentIntent m_intent = DocumentIntent::Close;
    const IEditorDocument* m_target = nullptr;
    std::filesystem::path m_path;
    std::function<void()> m_onConfirmed;
    std::string m_message;
};
}  // namespace editor
