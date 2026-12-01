#include "documents/DocumentRegistry.h"

#include "doctest/doctest.h"

#include <utility>

namespace
{
class TestDocument final : public editor::IEditorDocument
{
public:
    TestDocument(std::string name, bool dirty = false) : m_name(std::move(name)), m_dirty(dirty) {}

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
    TEST_CASE("closing clean documents in a selected range keeps dirty documents and active document")
    {
        editor::DocumentRegistry registry;
        addDocument(registry, "first");
        TestDocument* dirtyDocument = addDocument(registry, "dirty", true);
        addDocument(registry, "third");
        TestDocument* activeDocument = addDocument(registry, "active");

        std::size_t dirtyCount = 0;
        const std::size_t closedCount = registry.closeCleanDocuments({0, 1, 2}, dirtyCount);

        CHECK(closedCount == 2);
        CHECK(dirtyCount == 1);
        REQUIRE(registry.documents().size() == 2);
        CHECK(registry.documents()[0].get() == dirtyDocument);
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
        addDocument(registry, "dirty", true);
        TestDocument* activeDocument = addDocument(registry, "active");
        std::string message;

        CHECK_FALSE(registry.closeDocument(0, message));

        CHECK(registry.activeIndex() == 1);
        CHECK(registry.activeDocument() == activeDocument);
        CHECK(message == "Save or discard changes before closing.");
    }
}
