#include "core/EditorContext.h"
#include "core/ModalDialogService.h"
#include "core/ShortcutRouting.h"
#include "doctest/doctest.h"
#include "framework/documents/DocumentCloseService.h"
#include "framework/panels/PanelCatalog.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "modules/ContentModule.h"
#include "modules/DocumentCloseDialogModule.h"
#include "modules/MainMenuModule.h"
#include "modules/ModalDialogModule.h"
#include "modules/PanelVisibilityService.h"

#include <memory>
#include <string>
#include <vector>

namespace
{
using namespace editor;

class InputRoutingDocument final : public IEditorDocument
{
public:
    void setDirty(bool dirty) { m_dirty = dirty; }

    bool open(const std::filesystem::path& path) override
    {
        m_path = path;
        return true;
    }
    bool save() override
    {
        ++m_saveCalls;
        return true;
    }
    bool isDirty() const override { return m_dirty; }
    std::string getDisplayName() const override { return "Input routing document"; }
    const std::filesystem::path& path() const override { return m_path; }
    std::string lastError() const override { return {}; }
    bool canUndo() const override { return true; }
    bool undo() override
    {
        ++m_undoCalls;
        return true;
    }
    int undoCalls() const { return m_undoCalls; }
    int saveCalls() const { return m_saveCalls; }

private:
    std::filesystem::path m_path = "input-routing.test";
    bool m_dirty = true;
    int m_undoCalls = 0;
    int m_saveCalls = 0;
};

class InputRoutingGui
{
public:
    enum class Surface
    {
        Document,
        Tabs,
        TextInput,
        Popup,
        Modal,
    };

    InputRoutingGui()
    {
        ImGui::SetCurrentContext(m_context);
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.DisplaySize = {1280, 720};
        io.DeltaTime = 1.0f / 60.0f;
        // Exercise the advertised Ctrl shortcuts identically on macOS and other hosts.
        io.ConfigMacOSXBehaviors = false;
        io.ConfigInputTrickleEventQueue = false;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.Fonts->AddFontDefault();
        m_editorContext.services().add(std::make_shared<PanelCatalog>(std::vector<PanelDescriptor>{},
                                                                   std::vector<std::string>{}));
        m_editorContext.services().add(std::make_shared<PanelVisibilityService>());
        m_editorContext.services().add(std::make_shared<ModalDialogService>());
        m_editorContext.services().add(std::make_shared<DocumentCloseService>());
        auto document = std::make_unique<InputRoutingDocument>();
        m_document = document.get();
        m_editorContext.documents().openOrActivate(std::move(document));
        m_menu.onAttach(m_editorContext);
    }

    ~InputRoutingGui()
    {
        m_menu.onDetach(m_editorContext);
        for (auto* texture : ImGui::GetPlatformIO().Textures)
        {
            texture->SetTexID(ImTextureID_Invalid);
            texture->SetStatus(ImTextureStatus_Destroyed);
        }
        ImGui::DestroyContext(m_context);
        ImGui::SetCurrentContext(m_previous);
    }

    void frame(Surface surface = Surface::Document, bool activate = false,
               std::size_t activeDocumentAfterMenu = DocumentRegistry::npos)
    {
        // Runtime updates precede the ImGui backend's NewFrame. Queued input must
        // only dispatch once the current frame has consumed those events.
        m_menu.onUpdate(m_editorContext, ImGui::GetIO().DeltaTime);
        ImGui::NewFrame();
        ShortcutRoutingFrame shortcutRoutingFrame;
        m_menu.onImGuiRender(m_editorContext);
        if (activeDocumentAfterMenu != DocumentRegistry::npos)
            REQUIRE(m_editorContext.documents().setActiveIndex(activeDocumentAfterMenu));
        if (surface == Surface::Tabs)
        {
            ImGui::SetNextWindowPos({100, 100});
            ImGui::SetNextWindowSize({800, 500});
            m_content.onImGuiRender(m_editorContext);
        }
        else
        {
            ImGui::SetNextWindowPos({0, 30});
            ImGui::SetNextWindowSize({640, 480});
            ImGui::Begin("Input routing content", nullptr, ImGuiWindowFlags_NoSavedSettings);
            m_inputActive = false;
            if (surface == Surface::TextInput)
            {
                if (activate)
                    ImGui::SetKeyboardFocusHere();
                ImGui::InputText("Text", m_text, sizeof(m_text));
                m_inputActive = ImGui::IsItemActive();
            }
            else
            {
                ImGui::TextUnformatted("Document canvas");
            }

            if (surface == Surface::Popup || surface == Surface::Modal)
            {
                if (activate)
                    ImGui::OpenPopup("Input routing popup");
                const bool open = surface == Surface::Modal ? ImGui::BeginPopupModal("Input routing popup")
                                                            : ImGui::BeginPopup("Input routing popup");
                if (open)
                {
                    ImGui::TextUnformatted("Global actions are blocked here");
                    ImGui::EndPopup();
                }
            }
            ImGui::End();
        }
        m_closeDialog.onImGuiRender(m_editorContext);
        m_modal.onImGuiRender(m_editorContext);
        m_popupOpen = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        m_menu.onAfterImGuiRender(m_editorContext);
        ImGui::Render();

        // Complete the renderer texture protocol entirely on the CPU.
        for (auto* texture : ImGui::GetPlatformIO().Textures)
        {
            if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates)
            {
                texture->SetTexID(static_cast<ImTextureID>(texture->UniqueID + 1));
                texture->SetStatus(ImTextureStatus_OK);
            }
            else if (texture->Status == ImTextureStatus_WantDestroy)
            {
                texture->SetTexID(ImTextureID_Invalid);
                texture->SetStatus(ImTextureStatus_Destroyed);
            }
        }
    }

    void shortcut(ImGuiKey key, bool down)
    {
        auto& io = ImGui::GetIO();
        io.AddKeyEvent(ImGuiMod_Ctrl, down);
        io.AddKeyEvent(key, down);
    }

    void pressDiscard()
    {
        auto modal = m_editorContext.services().get<ModalDialogService>();
        modal->open("routing.close", "Close document",
                    [this](EditorContext&) { m_discardPos = ImGui::GetCursorScreenPos(); },
                    {{"Discard", [](EditorContext& context) {
                          std::string message;
                          return context.documents().closeDocument(0, message, true);
                      }}});
        frame();
        frame(); // Allow the auto-sized modal to settle before aiming at its first button.
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(m_discardPos.x + 5, m_discardPos.y + 5);
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        frame();
        REQUIRE(modal->hasDialog());
    }

    const IEditorDocument* activeDocument() { return m_editorContext.documents().activeDocument(); }
    const InputRoutingDocument& document() const { return *m_document; }
    ImGuiContext* context() const { return m_context; }
    void markDocumentClean() { m_document->setDirty(false); }
    const InputRoutingDocument& addSiblingDocument()
    {
        auto sibling = std::make_unique<InputRoutingDocument>();
        REQUIRE(sibling->open("input-routing-sibling.test"));
        const auto* result = sibling.get();
        m_editorContext.documents().openOrActivate(std::move(sibling));
        REQUIRE(m_editorContext.documents().setActiveIndex(0));
        return *result;
    }
    std::string text() const { return m_text; }
    bool inputActive() const { return m_inputActive; }
    bool popupOpen() const { return m_popupOpen; }

private:
    ImGuiContext* m_previous = ImGui::GetCurrentContext();
    ImGuiContext* m_context = ImGui::CreateContext();
    EditorContext m_editorContext;
    MainMenuModule m_menu;
    ContentModule m_content;
    DocumentCloseDialogModule m_closeDialog;
    ModalDialogModule m_modal;
    ImVec2 m_discardPos;
    InputRoutingDocument* m_document = nullptr;
    char m_text[128] = {};
    bool m_inputActive = false;
    bool m_popupOpen = false;
};

TEST_CASE("Ctrl+Z in text input uses native undo without document undo" * doctest::test_suite("EditorInputRouting"))
{
    InputRoutingGui gui;
    using Surface = InputRoutingGui::Surface;
    gui.frame(Surface::TextInput, true);
    gui.frame(Surface::TextInput);
    REQUIRE(gui.inputActive());
    ImGui::GetIO().AddInputCharactersUTF8("x");
    gui.frame(Surface::TextInput);
    REQUIRE(gui.text() == "x");
    gui.frame(Surface::TextInput);

    gui.shortcut(ImGuiKey_Z, true);
    gui.frame(Surface::TextInput);
    CHECK(gui.inputActive());
    CHECK(gui.text().empty());
    CHECK(gui.document().undoCalls() == 0);
    gui.shortcut(ImGuiKey_Z, false);
    gui.frame(Surface::TextInput);
    CHECK(gui.document().undoCalls() == 0);
}

TEST_CASE("Ctrl+Z outside text dispatches once in the current frame" * doctest::test_suite("EditorInputRouting"))
{
    InputRoutingGui gui;
    gui.frame();
    gui.frame();
    gui.shortcut(ImGuiKey_Z, true);
    CHECK(gui.document().undoCalls() == 0);
    gui.frame();
    CHECK(gui.document().undoCalls() == 1);
    // A held key and the following key-up must not dispatch the previous frame again.
    gui.frame();
    CHECK(gui.document().undoCalls() == 1);
    gui.shortcut(ImGuiKey_Z, false);
    gui.frame();
    gui.frame();
    CHECK(gui.document().undoCalls() == 1);
}

TEST_CASE("Ctrl+S during text entry does not save the document" * doctest::test_suite("EditorInputRouting"))
{
    InputRoutingGui gui;
    using Surface = InputRoutingGui::Surface;
    gui.frame(Surface::TextInput, true);
    gui.frame(Surface::TextInput);
    REQUIRE(gui.inputActive());
    ImGui::GetIO().AddInputCharactersUTF8("unsaved text");
    gui.frame(Surface::TextInput);
    REQUIRE(gui.text() == "unsaved text");
    gui.shortcut(ImGuiKey_S, true);
    gui.frame(Surface::TextInput);
    CHECK(gui.document().saveCalls() == 0);
    gui.shortcut(ImGuiKey_S, false);
    gui.frame(Surface::TextInput);
    CHECK(gui.document().saveCalls() == 0);
    CHECK(gui.text() == "unsaved text");
}

TEST_CASE("Ctrl+Z targets the document activated after the menu in the same frame" *
          doctest::test_suite("EditorInputRouting"))
{
    InputRoutingGui gui;
    const auto& sibling = gui.addSiblingDocument();
    gui.frame();
    gui.frame();
    gui.shortcut(ImGuiKey_Z, true);
    gui.frame(InputRoutingGui::Surface::Document, false, 1);
    CHECK(gui.document().undoCalls() == 0);
    CHECK(sibling.undoCalls() == 1);
    gui.shortcut(ImGuiKey_Z, false);
    gui.frame();
    gui.frame();
    CHECK(gui.document().undoCalls() == 0);
    CHECK(sibling.undoCalls() == 1);
}

TEST_CASE("Popup opened after the menu suppresses a shortcut in that same frame" *
          doctest::test_suite("EditorInputRouting"))
{
    InputRoutingGui gui;
    using Surface = InputRoutingGui::Surface;
    Surface surface = Surface::Popup;
    SUBCASE("popup") { surface = Surface::Popup; }
    SUBCASE("modal") { surface = Surface::Modal; }
    gui.frame();
    gui.frame();
    gui.shortcut(ImGuiKey_Z, true);
    gui.frame(surface, true);
    REQUIRE(gui.popupOpen());
    CHECK(gui.document().undoCalls() == 0);
    gui.shortcut(ImGuiKey_Z, false);
    gui.frame(surface);
    CHECK(gui.document().undoCalls() == 0);
}

TEST_CASE("Dismissing a close modal suppresses shortcuts on the successor document" *
          doctest::test_suite("EditorInputRouting"))
{
    InputRoutingGui gui;
    const auto& sibling = gui.addSiblingDocument();
    ImGuiKey key = ImGuiKey_Z;
    SUBCASE("undo") { key = ImGuiKey_Z; }
    SUBCASE("save") { key = ImGuiKey_S; }
    gui.frame();
    gui.pressDiscard();
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    gui.shortcut(key, true);
    gui.frame();
    REQUIRE(gui.activeDocument() == &sibling);
    CHECK(sibling.undoCalls() == 0);
    CHECK(sibling.saveCalls() == 0);

    gui.shortcut(key, false);
    gui.frame();
    gui.shortcut(key, true);
    gui.frame();
    CHECK(sibling.undoCalls() == (key == ImGuiKey_Z ? 1 : 0));
    CHECK(sibling.saveCalls() == (key == ImGuiKey_S ? 1 : 0));
}

TEST_CASE("Closing a clean tab from its context menu captures concurrent shortcuts" *
          doctest::test_suite("EditorInputRouting"))
{
    InputRoutingGui gui;
    const auto& sibling = gui.addSiblingDocument();
    gui.markDocumentClean();
    ImGuiKey key = ImGuiKey_Z;
    SUBCASE("undo") { key = ImGuiKey_Z; }
    SUBCASE("save") { key = ImGuiKey_S; }

    const auto tabs = InputRoutingGui::Surface::Tabs;
    gui.frame(tabs);
    gui.frame(tabs);
    const auto* original = gui.activeDocument();
    REQUIRE(original == &gui.document());
    const auto* content = ImGui::FindWindowByName(panel_id::Content);
    REQUIRE(content);
    const auto tabStart = content->DC.CursorStartPos;
    auto& io = ImGui::GetIO();
    io.AddMousePosEvent(tabStart.x + 20, tabStart.y + 8);
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    gui.frame(tabs);
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    gui.frame(tabs);
    gui.frame(tabs); // Let the context menu finish sizing before targeting its first item.
    REQUIRE(gui.popupOpen());
    const auto* popup = gui.context()->OpenPopupStack.back().Window;
    REQUIRE(popup);
    const auto closeStart = popup->DC.CursorStartPos;
    io.AddMousePosEvent(closeStart.x + 12, closeStart.y + 6);
    gui.frame(tabs);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    gui.frame(tabs);
    REQUIRE(gui.popupOpen());
    REQUIRE(gui.activeDocument() == original);

    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    gui.shortcut(key, true);
    gui.frame(tabs);
    REQUIRE_FALSE(gui.popupOpen());
    REQUIRE(gui.activeDocument() == &sibling);
    CHECK(sibling.undoCalls() == 0);
    CHECK(sibling.saveCalls() == 0);

    // A different key creates a fresh press on the immediately following frame.
    io.AddKeyEvent(key, false);
    io.AddKeyEvent(key == ImGuiKey_Z ? ImGuiKey_S : ImGuiKey_Z, true);
    gui.frame(tabs);
    CHECK(sibling.undoCalls() == (key == ImGuiKey_Z ? 0 : 1));
    CHECK(sibling.saveCalls() == (key == ImGuiKey_S ? 0 : 1));
}

TEST_CASE("Shortcut capture is isolated to its ImGui context lifetime" * doctest::test_suite("EditorInputRouting"))
{
    {
        InputRoutingGui oldGui;
        ImGui::NewFrame();
        {
            ShortcutRoutingFrame routingFrame;
            ShortcutRoutingFrame::capture();
            CHECK_FALSE(canRouteGlobalShortcut());
        }
        ImGui::EndFrame();
    }

    InputRoutingGui recreatedGui;
    recreatedGui.shortcut(ImGuiKey_Z, true);
    recreatedGui.frame();
    CHECK(recreatedGui.document().undoCalls() == 1);
}

TEST_CASE("Nested ImGui contexts preserve independent shortcut captures" * doctest::test_suite("EditorInputRouting"))
{
    InputRoutingGui firstGui;
    ImGui::NewFrame();
    ImGuiContext* firstContext = firstGui.context();
    {
        ShortcutRoutingFrame firstFrame;
        ShortcutRoutingFrame::capture();
        CHECK_FALSE(canRouteGlobalShortcut());

        InputRoutingGui secondGui;
        ImGui::NewFrame();
        {
            ShortcutRoutingFrame secondFrame;
            CHECK(canRouteGlobalShortcut());
            ImGui::SetCurrentContext(firstContext);
            CHECK_FALSE(canRouteGlobalShortcut());
            ImGui::SetCurrentContext(secondGui.context());
            ShortcutRoutingFrame::capture();
            CHECK_FALSE(canRouteGlobalShortcut());
            ImGui::SetCurrentContext(firstContext);
            CHECK_FALSE(canRouteGlobalShortcut());
            ImGui::SetCurrentContext(secondGui.context());
        }
        ImGui::EndFrame();
    }
    ImGui::EndFrame();
}

TEST_CASE("Popup and modal suppress global document shortcuts" * doctest::test_suite("EditorInputRouting"))
{
    InputRoutingGui gui;
    using Surface = InputRoutingGui::Surface;
    Surface surface = Surface::Popup;
    SUBCASE("popup") { surface = Surface::Popup; }
    SUBCASE("modal") { surface = Surface::Modal; }
    gui.frame();
    gui.frame(surface, true);
    gui.frame(surface);
    REQUIRE(gui.popupOpen());

    gui.shortcut(ImGuiKey_Z, true);
    gui.frame(surface);
    CHECK(gui.document().undoCalls() == 0);
    gui.shortcut(ImGuiKey_Z, false);
    gui.frame(surface);
    CHECK(gui.document().undoCalls() == 0);

    gui.shortcut(ImGuiKey_S, true);
    gui.frame(surface);
    CHECK(gui.document().saveCalls() == 0);
    gui.shortcut(ImGuiKey_S, false);
    gui.frame(surface);
    CHECK(gui.document().saveCalls() == 0);
}
}  // namespace
