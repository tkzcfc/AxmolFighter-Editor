#include "framework/documents/DocumentRegistry.h"

#include "doctest/doctest.h"

#include <utility>

namespace
{
class TestDocument final : public editor::IEditorDocument
{
public:
    TestDocument(std::string name, bool dirty = false, editor::DocumentId* idAtDestruction = nullptr)
        : m_name(std::move(name)), m_dirty(dirty), m_idAtDestruction(idAtDestruction)
    {}
    ~TestDocument() override
    {
        if (m_idAtDestruction)
            *m_idAtDestruction = documentId();
    }

    bool open(const std::filesystem::path& path) override
    {
        m_path = path;
        return true;
    }
    bool save() override
    {
        m_dirty = false;
        return true;
    }
    bool isDirty() const override { return m_dirty; }
    std::string getDisplayName() const override { return m_name; }
    const std::filesystem::path& path() const override { return m_path; }
    std::string lastError() const override { return {}; }

private:
    std::string m_name;
    bool m_dirty = false;
    std::filesystem::path m_path;
    editor::DocumentId* m_idAtDestruction = nullptr;
};

TestDocument* addDocument(editor::DocumentRegistry& registry, std::string name, bool dirty = false)
{
    auto document = std::make_unique<TestDocument>(std::move(name), dirty);
    document->open(document->getDisplayName());
    auto* result = document.get();
    registry.openOrActivate(std::move(document));
    return result;
}
}  // namespace

TEST_SUITE("DocumentRegistry")
{
    TEST_CASE("document IDs are unique, stable, and queryable for registered instances")
    {
        editor::DocumentRegistry registry;
        TestDocument* first = addDocument(registry, "first");
        const editor::DocumentId firstId = first->documentId();
        TestDocument* second = addDocument(registry, "second");
        const editor::DocumentId secondId = second->documentId();

        REQUIRE(static_cast<bool>(firstId));
        REQUIRE(static_cast<bool>(secondId));
        CHECK(firstId != secondId);
        CHECK(registry.findById(firstId) == first);
        CHECK(registry.findById(secondId) == second);
        const editor::DocumentRegistry& constRegistry = registry;
        CHECK(constRegistry.findById(firstId) == first);

        TestDocument copy = *first;
        CHECK_FALSE(static_cast<bool>(copy.documentId()));

        REQUIRE(first->open(first->path()));
        CHECK(first->documentId() == firstId);

        REQUIRE(registry.setActiveIndex(0));
        CHECK(first->documentId() == firstId);
        CHECK(second->documentId() == secondId);
    }

    TEST_CASE("closing a document releases its ID without reusing it")
    {
        editor::DocumentId idAtDestruction{99};
        editor::DocumentRegistry registry;
        auto firstDocument = std::make_unique<TestDocument>("first", false, &idAtDestruction);
        REQUIRE(firstDocument->open("first"));
        TestDocument* first = firstDocument.get();
        REQUIRE(registry.openOrActivate(std::move(firstDocument)) == first);
        const editor::DocumentId firstId = first->documentId();
        REQUIRE(static_cast<bool>(firstId));
        std::string message;

        REQUIRE(registry.closeDocument(0, message));

        CHECK(idAtDestruction == editor::DocumentId{});
        CHECK(registry.findById(firstId) == nullptr);
        TestDocument* next = addDocument(registry, "next");
        CHECK(static_cast<bool>(next->documentId()));
        CHECK(next->documentId() != firstId);
    }

    TEST_CASE("path dedup retains the registered instance ID")
    {
        editor::DocumentId duplicateIdAtDestruction{99};
        editor::DocumentRegistry registry;
        auto original = std::make_unique<TestDocument>("original");
        REQUIRE(original->open("same-path"));
        TestDocument* originalPointer = original.get();
        REQUIRE(registry.openOrActivate(std::move(original)) == originalPointer);
        const editor::DocumentId originalId = originalPointer->documentId();

        auto duplicate = std::make_unique<TestDocument>("duplicate", false, &duplicateIdAtDestruction);
        REQUIRE(duplicate->open("folder/../same-path"));
        bool activatedExisting = false;
        CHECK(registry.openOrActivate(std::move(duplicate), &activatedExisting) == originalPointer);

        CHECK(activatedExisting);
        CHECK(registry.documents().size() == 1);
        CHECK(registry.findByPath("same-path") == originalPointer);
        CHECK(registry.findById(originalId) == originalPointer);
        CHECK(originalPointer->documentId() == originalId);
        CHECK(duplicateIdAtDestruction == editor::DocumentId{});

        std::string message;
        REQUIRE(registry.closeDocument(0, message));
        CHECK(registry.findById(originalId) == nullptr);
        auto reopened = std::make_unique<TestDocument>("reopened");
        REQUIRE(reopened->open("same-path"));
        TestDocument* reopenedPointer = reopened.get();
        REQUIRE(registry.openOrActivate(std::move(reopened)) == reopenedPointer);
        CHECK(static_cast<bool>(reopenedPointer->documentId()));
        CHECK(reopenedPointer->documentId() != originalId);
        CHECK(registry.findByPath("same-path") == reopenedPointer);
    }

    TEST_CASE("bulk close releases IDs for removed clean documents")
    {
        editor::DocumentId idAtDestruction{99};
        editor::DocumentRegistry registry;
        auto document = std::make_unique<TestDocument>("first", false, &idAtDestruction);
        REQUIRE(document->open("first"));
        TestDocument* rawDocument = document.get();
        registry.openOrActivate(std::move(document));
        const editor::DocumentId id = rawDocument->documentId();
        REQUIRE(static_cast<bool>(id));

        std::size_t dirtyCount = 0;
        CHECK(registry.closeCleanDocuments(dirtyCount) == 1);

        CHECK(dirtyCount == 0);
        CHECK(idAtDestruction == editor::DocumentId{});
        CHECK(registry.findById(id) == nullptr);
    }

    TEST_CASE("closing clean documents in a selected range keeps dirty documents and active document")
    {
        editor::DocumentRegistry registry;
        addDocument(registry, "first");
        TestDocument* dirtyDocument = addDocument(registry, "dirty", true);
        const editor::DocumentId dirtyId = dirtyDocument->documentId();
        addDocument(registry, "third");
        TestDocument* activeDocument = addDocument(registry, "active");

        std::size_t dirtyCount = 0;
        const std::size_t closedCount = registry.closeCleanDocuments({0, 1, 2}, dirtyCount);

        CHECK(closedCount == 2);
        CHECK(dirtyCount == 1);
        REQUIRE(registry.documents().size() == 2);
        CHECK(registry.documents()[0].get() == dirtyDocument);
        CHECK(dirtyDocument->documentId() == dirtyId);
        CHECK(registry.findById(dirtyId) == dirtyDocument);
        CHECK(registry.activeDocument() == activeDocument);
        CHECK(registry.activeIndex() == 1);
    }

    TEST_CASE("closing the active clean document selects its next remaining neighbor")
    {
        editor::DocumentRegistry registry;
        addDocument(registry, "first");
        addDocument(registry, "active");
        TestDocument* nextDocument = addDocument(registry, "next");
        REQUIRE(registry.setActiveIndex(1));
        const std::size_t previousRevision = registry.activeRevision();

        std::size_t dirtyCount = 0;
        CHECK(registry.closeCleanDocuments({1}, dirtyCount) == 1);

        CHECK(dirtyCount == 0);
        CHECK(registry.activeDocument() == nextDocument);
        CHECK(registry.activeIndex() == 1);
        CHECK(registry.activeRevision() == previousRevision + 1);
    }

    TEST_CASE("failed dirty close does not change the active document")
    {
        editor::DocumentRegistry registry;
        TestDocument* dirtyDocument = addDocument(registry, "dirty", true);
        const editor::DocumentId dirtyId = dirtyDocument->documentId();
        TestDocument* activeDocument = addDocument(registry, "active");
        std::string message;

        CHECK_FALSE(registry.closeDocument(0, message));

        CHECK(registry.activeIndex() == 1);
        CHECK(registry.activeDocument() == activeDocument);
        CHECK(registry.findById(dirtyId) == dirtyDocument);
        CHECK(dirtyDocument->documentId() == dirtyId);
        CHECK(message == "Save or discard changes before closing.");
    }
}
