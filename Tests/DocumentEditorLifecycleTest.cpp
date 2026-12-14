#include "core/EditorContext.h"
#include "document_editors/DocumentEditorRegistry.h"
#include "imgui.h"
#include "modules/ContentModule.h"
#include "modules/DocumentEditorPanelsModule.h"
#include "modules/InspectorModule.h"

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
        lastDocument = document.documentId();
        ++updates;
    }
    void onDeactivate(EditorContext&) override { ++deactivations; }
    void onDocumentClosed(EditorContext&, DocumentId documentId) override { closedDocuments.push_back(documentId); }
    void drawContent(EditorContext&, IEditorDocument& document) override { recordDraw(document); }
    void drawInspector(EditorContext&, IEditorDocument& document) override { recordDraw(document); }
    void drawBottomPanel(EditorContext&, IEditorDocument& document, std::string_view) override { recordDraw(document); }
    const std::vector<DocumentBottomPanelDescriptor>& bottomPanels() const override
    {
        static const std::vector<DocumentBottomPanelDescriptor> panels = {{"Spy", "Spy"}};
        return m_type == typeid(TabDocument) ? panels : IDocumentEditor::bottomPanels();
    }

    DocumentId lastDocument;
    int updates = 0;
    int deactivations = 0;
    std::vector<DocumentId> closedDocuments;
    int deactivationsAtDraw = 0;
    int draws = 0;
    ImGuiID widgetId = 0;

private:
    void recordDraw(IEditorDocument& document)
    {
        lastDocument = document.documentId();
        deactivationsAtDraw = deactivations;
        ++draws;
        widgetId = ImGui::GetID("SharedWidget");
    }

    std::type_index m_type;
};

TEST_CASE("Document editor deactivates once per document instance change")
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
    CHECK(tabs.lastDocument == b->documentId());
    CHECK(tabs.updates == 1);
    CHECK(other.updates == 0);

    REQUIRE(documents.setActiveIndex(0));
    module.onUpdate(context, 0.016f);
    CHECK(tabs.lastDocument == a->documentId());
    CHECK(tabs.updates == 2);
    CHECK(tabs.deactivations == 1);

    auto* c = documents.openOrActivate(std::make_unique<OtherDocument>("c"));
    module.onUpdate(context, 0.016f);
    CHECK(tabs.deactivations == 2);
    CHECK(other.lastDocument == c->documentId());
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
    CHECK(tabs.deactivations == 2);
    CHECK(tabs.updates == 2);
}

TEST_CASE("Closing an inactive document notifies every editor once during synchronization")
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
    const auto tabId = context.documents().openOrActivate(std::make_unique<TabDocument>("inactive"))->documentId();
    const auto otherId = context.documents().openOrActivate(std::make_unique<OtherDocument>("active"))->documentId();
    module.onUpdate(context, 0.016f);
    CHECK(other.lastDocument == otherId);
    CHECK(tabs.closedDocuments.empty());
    CHECK(other.closedDocuments.empty());

    REQUIRE(context.documents().closeDocument(0, error));
    module.onUpdate(context, 0.016f);
    CHECK(other.lastDocument == otherId);
    CHECK(other.updates == 2);
    CHECK(other.deactivations == 0);
    CHECK(tabs.closedDocuments == std::vector<DocumentId>{tabId});
    CHECK(other.closedDocuments == std::vector<DocumentId>{tabId});

    module.onUpdate(context, 0.016f);
    CHECK(tabs.closedDocuments == std::vector<DocumentId>{tabId});
    CHECK(other.closedDocuments == std::vector<DocumentId>{tabId});
}

class DispatchGui
{
public:
    DispatchGui()
    {
        ImGui::SetCurrentContext(m_context);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.DisplaySize = {1280, 720};
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.Fonts->AddFontDefault();
    }
    ~DispatchGui()
    {
        for (auto* texture : ImGui::GetPlatformIO().Textures)
        {
            texture->SetTexID(ImTextureID_Invalid);
            texture->SetStatus(ImTextureStatus_Destroyed);
        }
        ImGui::DestroyContext(m_context);
        ImGui::SetCurrentContext(m_previous);
    }

private:
    ImGuiContext* m_previous = ImGui::GetCurrentContext();
    ImGuiContext* m_context = ImGui::CreateContext();
};

TEST_CASE("First panel draw after a tab switch deactivates before dispatch without ticking")
{
    DispatchGui gui;
    EditorContext context;
    auto registry = std::make_shared<DocumentEditorRegistry>();
    context.services().add(registry);
    auto editor = std::make_unique<SpyEditor>(typeid(TabDocument));
    const auto& spy = *editor;
    std::string message;
    REQUIRE(registry->registerEditor(std::move(editor), message));
    DocumentEditorPanelsModule panels;
    ContentModule content;
    InspectorModule inspector;
    IEditorModule* firstPanel = nullptr;
    SUBCASE("content first") { firstPanel = &content; }
    SUBCASE("inspector first") { firstPanel = &inspector; }
    SUBCASE("bottom panel first") { firstPanel = &panels; }
    if (!firstPanel)
        return;

    auto& documents = context.documents();
    const auto a = documents.openOrActivate(std::make_unique<TabDocument>("a"))->documentId();
    const auto b = documents.openOrActivate(std::make_unique<TabDocument>("b"))->documentId();
    panels.onAttach(context);
    ImGui::NewFrame();
    panels.onUpdate(context, 0.016f);
    CHECK(spy.lastDocument == b);
    REQUIRE(documents.setActiveIndex(0));
    firstPanel->onImGuiRender(context);
    CHECK(spy.draws == 1);
    CHECK(spy.lastDocument == a);
    CHECK(spy.deactivationsAtDraw == 1);
    const auto originalWidget = spy.widgetId;
    if (firstPanel != &content)
        content.onImGuiRender(context);
    if (firstPanel != &inspector)
        inspector.onImGuiRender(context);
    if (firstPanel != &panels)
        panels.onImGuiRender(context);
    ImGui::EndFrame();
    CHECK(spy.draws == 3);
    CHECK(spy.updates == 1);
    CHECK(spy.deactivations == 1);

    REQUIRE(documents.closeDocument(0, message));
    const auto reopened = documents.openOrActivate(std::make_unique<TabDocument>("a"))->documentId();
    REQUIRE(reopened != a);
    ImGui::NewFrame();
    firstPanel->onImGuiRender(context);
    ImGui::EndFrame();
    CHECK(spy.lastDocument == reopened);
    CHECK(spy.widgetId != originalWidget);
    CHECK(spy.deactivationsAtDraw == 2);
    CHECK(spy.updates == 1);
    panels.onUpdate(context, 0.016f);
    CHECK(spy.updates == 2);
    CHECK(spy.deactivations == 2);
    panels.onDetach(context);
    panels.onDetach(context);
    CHECK(spy.deactivations == 3);
}
}  // namespace
