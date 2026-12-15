#include "framework/documents/DocumentCloseService.h"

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
        m_targetId = registry.documents()[index]->documentId();
        if (intent == DocumentIntent::Reload)
            m_reloadPath = registry.documents()[index]->path();
        break;
    case DocumentIntent::Exit:
    case DocumentIntent::Restart:
    case DocumentIntent::ApplyWorkspace:
        m_onConfirmed = std::move(onConfirmed);
        break;
    }
    m_pending = true;
}

void DocumentCloseService::clearRequest()
{
    m_pending = false;
    m_targetId = {};
    m_reloadPath.clear();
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
        if (documents[index]->documentId() == m_targetId)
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
    if (!m_targetId)
        return registry.hasDirtyDocuments();
    const auto* document = registry.findById(m_targetId);
    return document && document->isDirty();
}

std::string DocumentCloseService::targetName(DocumentRegistry& registry) const
{
    const auto* document = registry.findById(m_targetId);
    return document ? document->getDisplayName() : std::string{};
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

    if (!m_targetId)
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

    auto* document = registry.findById(m_targetId);
    if (!document)
    {
        clearRequest();
        m_message = "The requested document is no longer open.";
        return false;
    }

    if (choice == UnsavedChoice::Save && document->isDirty() && !document->save())
    {
        m_message = "Save failed: " + document->lastError();
        return false;
    }
    if (m_intent == DocumentIntent::Close)
    {
        if (!registry.closeDocument(targetIndex(registry), m_message, choice == UnsavedChoice::Discard))
            return false;
    }
    else if (!document->open(m_reloadPath))
    {
        m_message = "Reload failed: " + document->lastError();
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
