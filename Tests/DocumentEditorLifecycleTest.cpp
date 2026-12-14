#include "core/EditorContext.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "modules/DocumentEditorPanelsModule.h"

#include "doctest/doctest.h"

namespace
{
using namespace editor;

class TabDocument : public IEditorDocument
{
public:
    explicit TabDocument(const char* name) : m_path(name) {}
    bool open(const std::filesystem::path& path) override
    {
        m_path = path;
        return true;
    }
    bool save() override { return true; }
    bool isDirty() const override { return false; }
    std::string getDisplayName() const override { return m_path.string(); }
    const std::filesystem::path& path() const override { return m_path; }
    std::string lastError() const override { return {}; }

private:
    std::filesystem::path m_path;
};

class OtherDocument final : public TabDocument
{
public:
    using TabDocument::TabDocument;
};

class SpyEditor final : public IDocumentEditor
{
public:
    explicit SpyEditor(std::type_index type) : m_type(type) {}
    std::type_index documentType() const override { return m_type; }
    void update(EditorContext&, IEditorDocument& document, float) override
    {
        lastDocument = &document;
        ++updates;
    }
    void onDeactivate(EditorContext&) override { ++deactivations; }
    void drawContent(EditorContext&, IEditorDocument&) override {}
    void drawInspector(EditorContext&, IEditorDocument&) override {}
    void drawBottomPanel(EditorContext&, IEditorDocument&, std::string_view) override {}

    IEditorDocument* lastDocument = nullptr;
    int updates = 0;
    int deactivations = 0;

private:
    std::type_index m_type;
};

TEST_CASE("Document editor follows the selected tab and deactivates once per editor change")
{
    EditorContext context;
    auto registry = std::make_shared<DocumentEditorRegistry>();
    context.services().add(registry);
    auto first = std::make_unique<SpyEditor>(typeid(TabDocument));
    auto second = std::make_unique<SpyEditor>(typeid(OtherDocument));
    const auto& tabs = *first;
    const auto& other = *second;
    std::string error;
    REQUIRE(registry->registerEditor(std::move(first), error));
    REQUIRE(registry->registerEditor(std::move(second), error));

    DocumentEditorPanelsModule module;
    module.onAttach(context);
    auto& documents = context.documents();
    auto* a = documents.openOrActivate(std::make_unique<TabDocument>("a"));
    auto* b = documents.openOrActivate(std::make_unique<TabDocument>("b"));
    module.onUpdate(context, 0.016f);
    CHECK(tabs.lastDocument == b);
    CHECK(tabs.updates == 1);
    CHECK(other.updates == 0);

    REQUIRE(documents.setActiveIndex(0));
    module.onUpdate(context, 0.016f);
    CHECK(tabs.lastDocument == a);
    CHECK(tabs.updates == 2);
    CHECK(tabs.deactivations == 0);

    auto* c = documents.openOrActivate(std::make_unique<OtherDocument>("c"));
    module.onUpdate(context, 0.016f);
    CHECK(tabs.deactivations == 1);
    CHECK(other.lastDocument == c);
    CHECK(other.updates == 1);
    CHECK(other.deactivations == 0);

    SUBCASE("closing all tabs deactivates the editor before detach")
    {
        std::size_t dirtyCount = 0;
        REQUIRE(documents.closeCleanDocuments(dirtyCount) == 3);
        module.onUpdate(context, 0.016f);
        CHECK(other.deactivations == 1);
        module.onDetach(context);
    }
    SUBCASE("detaching with an active tab deactivates its editor")
    {
        module.onDetach(context);
        CHECK(other.deactivations == 1);
        module.onDetach(context);
    }
    CHECK(other.deactivations == 1);
    CHECK(other.updates == 1);
    CHECK(tabs.deactivations == 1);
    CHECK(tabs.updates == 2);
}
}  // namespace
