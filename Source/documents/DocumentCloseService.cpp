#include "documents/DocumentCloseService.h"

#include <utility>

namespace editor
{
void DocumentCloseService::request(DocumentRegistry& registry, DocumentIntent intent, std::size_t index,
                                   std::function<void()> onConfirmed)
{
    clearRequest();
    m_intent = intent;
    switch (intent)
    {
    case DocumentIntent::Close:
    case DocumentIntent::Reload:
        if (index >= registry.documents().size())
            return;
        m_target = registry.documents()[index].get();
        m_path = m_target->path();
        break;
    case DocumentIntent::Exit:
    case DocumentIntent::Restart:
        m_onConfirmed = std::move(onConfirmed);
        break;
    }
    m_pending = true;
}

void DocumentCloseService::clearRequest()
{
    m_pending = false;
    m_target = nullptr;
    m_path.clear();
    m_onConfirmed = {};
    m_message.clear();
}

bool DocumentCloseService::hasRequest() const
{
    return m_pending;
}

DocumentIntent DocumentCloseService::intent() const
{
    return m_intent;
}

std::size_t DocumentCloseService::targetIndex(const DocumentRegistry& registry) const
{
    const auto& documents = registry.documents();
    for (std::size_t index = 0; index < documents.size(); ++index)
    {
        if (documents[index].get() == m_target && documents[index]->path() == m_path)
            return index;
    }
    return DocumentRegistry::npos;
}

bool DocumentCloseService::needsConfirmation(DocumentRegistry& registry) const
{
    if (!m_pending)
        return false;
    // A failed reload can leave a clean document. Require an explicit retry.
    if (!m_message.empty())
        return true;
    if (!m_target)
        return registry.hasDirtyDocuments();
    const auto index = targetIndex(registry);
    return index != DocumentRegistry::npos && registry.documents()[index]->isDirty();
}

std::string DocumentCloseService::targetName(DocumentRegistry& registry) const
{
    if (!m_target)
        return {};
    const auto index = targetIndex(registry);
    return index == DocumentRegistry::npos ? std::string{} : registry.documents()[index]->getDisplayName();
}

bool DocumentCloseService::resolve(DocumentRegistry& registry, UnsavedChoice choice)
{
    if (!m_pending)
        return false;
    if (choice == UnsavedChoice::Cancel)
    {
        clearRequest();
        return true;
    }

    if (!m_target)
    {
        std::size_t savedCount = 0;
        if (choice == UnsavedChoice::Save && !registry.saveAll(m_message, savedCount))
            return false;

        auto confirmed = std::move(m_onConfirmed);
        clearRequest();
        if (confirmed)
            confirmed();
        return true;
    }

    const auto index = targetIndex(registry);
    if (index == DocumentRegistry::npos)
    {
        clearRequest();
        m_message = "The requested document is no longer open.";
        return false;
    }

    auto& document = *registry.documents()[index];
    if (choice == UnsavedChoice::Save && document.isDirty() && !document.save())
    {
        m_message = "Save failed: " + document.lastError();
        return false;
    }
    if (m_intent == DocumentIntent::Close)
    {
        if (!registry.closeDocument(index, m_message, choice == UnsavedChoice::Discard))
            return false;
    }
    else if (!document.open(m_path))
    {
        m_message = "Reload failed: " + document.lastError();
        return false;
    }
    clearRequest();
    return true;
}

const std::string& DocumentCloseService::message() const
{
    return m_message;
}
}  // namespace editor
