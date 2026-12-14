#include "framework/documents/DocumentCloseService.h"

#include "doctest/doctest.h"

#include <memory>

namespace
{
using namespace editor;

struct DocumentState
{
    bool dirty = true;
    bool saveFails = false;
    bool openFails = false;
    int saves = 0;
    int opens = 0;
    std::filesystem::path openedPath;
};

class MockDocument final : public IEditorDocument
{
public:
    MockDocument(const char* path, DocumentState& state) : m_path(path), m_state(state) {}

    bool open(const std::filesystem::path& path) override
    {
        ++m_state.opens;
        m_state.openedPath = path;
        if (m_state.openFails)
            return false;
        m_state.dirty = false;
        return true;
    }

    bool save() override
    {
        ++m_state.saves;
        if (m_state.saveFails)
            return false;
        m_state.dirty = false;
        return true;
    }

    bool isDirty() const override { return m_state.dirty; }
    std::string getDisplayName() const override { return m_path.filename().string(); }
    const std::filesystem::path& path() const override { return m_path; }
    std::string lastError() const override { return "mock failure"; }

private:
    std::filesystem::path m_path;
    DocumentState& m_state;
};

TEST_SUITE("DocumentCloseService")
{
    TEST_CASE("close and reload follow the requested document when clean tabs close")
    {
        DocumentState clean, target, other;
        clean.dirty = false;
        DocumentRegistry registry;
        registry.openOrActivate(std::make_unique<MockDocument>("clean", clean));
        registry.openOrActivate(std::make_unique<MockDocument>("dir/target", target));
        auto* active = registry.openOrActivate(std::make_unique<MockDocument>("other", other));
        DocumentCloseService service;
        int callbacks = 0;
        for (auto intent : {DocumentIntent::Close, DocumentIntent::Reload})
        {
            SUBCASE(intent == DocumentIntent::Close ? "close" : "reload")
            {
                service.request(registry, intent, 1, [&] { ++callbacks; });
                std::size_t dirtyCount = 0;
                REQUIRE(registry.closeCleanDocuments(dirtyCount) == 1);
                CHECK(dirtyCount == 2);
                CHECK(service.targetName(registry) == "target");
                CHECK(service.needsConfirmation(registry));
                target.saveFails = true;
                CHECK_FALSE(service.resolve(registry, UnsavedChoice::Save));
                CHECK(service.hasRequest());
                CHECK(service.message().find("mock failure") != std::string::npos);
                CHECK(target.opens == 0);
                target.saveFails = false;
                REQUIRE(service.resolve(registry, UnsavedChoice::Save));
                CHECK(target.saves == 2);
                if (intent == DocumentIntent::Close)
                {
                    CHECK(registry.documents().size() == 1);
                    CHECK(target.opens == 0);
                }
                else
                {
                    CHECK(registry.documents().size() == 2);
                    CHECK(target.opens == 1);
                    CHECK(target.openedPath == std::filesystem::path("dir/target"));
                }
                CHECK(registry.activeDocument() == active);
                CHECK(other.saves == 0);
                CHECK(other.opens == 0);
                CHECK(callbacks == 0);
                CHECK_FALSE(service.hasRequest());
                CHECK(service.message().empty());
            }
        }
    }

    TEST_CASE("a removed target cannot close its successor")
    {
        DocumentState target, other;
        DocumentRegistry registry;
        registry.openOrActivate(std::make_unique<MockDocument>("target", target));
        auto* active = registry.openOrActivate(std::make_unique<MockDocument>("other", other));
        DocumentCloseService service;
        service.request(registry, DocumentIntent::Close, 0);
        std::string message;
        REQUIRE(registry.closeDocument(0, message, true));
        CHECK_FALSE(service.resolve(registry, UnsavedChoice::Discard));
        CHECK_FALSE(service.hasRequest());
        CHECK(registry.activeDocument() == active);
    }

    TEST_CASE("pending close and reload reject a replacement opened at the same path")
    {
        for (auto intent : {DocumentIntent::Close, DocumentIntent::Reload})
        {
            CAPTURE(intent);
            DocumentState original, replacement;
            DocumentRegistry registry;
            const auto originalId =
                registry.openOrActivate(std::make_unique<MockDocument>("target", original))->documentId();
            DocumentCloseService service;
            service.request(registry, intent, 0);
            std::string message;
            REQUIRE(registry.closeDocument(0, message, true));
            const auto replacementId =
                registry.openOrActivate(std::make_unique<MockDocument>("target", replacement))->documentId();
            REQUIRE(replacementId != originalId);

            CHECK(service.targetName(registry).empty());
            CHECK_FALSE(service.needsConfirmation(registry));
            CHECK_FALSE(service.resolve(registry, UnsavedChoice::Save));
            CHECK_FALSE(service.hasRequest());
            CHECK(service.message() == "The requested document is no longer open.");
            CHECK(replacement.saves == 0);
            CHECK(replacement.opens == 0);
            CHECK(replacement.dirty);
            CHECK(registry.findById(replacementId) != nullptr);
        }
    }

    TEST_CASE("clean reload failure waits for explicit retry even with another dirty tab")
    {
        DocumentState target, other;
        target.dirty = false;
        target.openFails = true;
        DocumentRegistry registry;
        registry.openOrActivate(std::make_unique<MockDocument>("target", target));
        registry.openOrActivate(std::make_unique<MockDocument>("other", other));
        DocumentCloseService service;
        service.request(registry, DocumentIntent::Reload, 0);
        CHECK_FALSE(service.needsConfirmation(registry));
        CHECK(target.opens == 0);
        CHECK_FALSE(service.resolve(registry, UnsavedChoice::Save));
        CHECK(target.opens == 1);
        CHECK(service.message().find("mock failure") != std::string::npos);
        CHECK(service.needsConfirmation(registry));
        target.openFails = false;
        REQUIRE(service.resolve(registry, UnsavedChoice::Save));
        CHECK(target.opens == 2);
        CHECK(target.saves == 0);
        CHECK(other.saves == 0);
    }

    TEST_CASE("discard bypasses save for dirty reload and close")
    {
        DocumentState target;
        DocumentRegistry registry;
        registry.openOrActivate(std::make_unique<MockDocument>("target", target));
        DocumentCloseService service;
        service.request(registry, DocumentIntent::Reload, 0);
        REQUIRE(service.resolve(registry, UnsavedChoice::Discard));
        CHECK(target.opens == 1);
        target.dirty = true;
        service.request(registry, DocumentIntent::Close, 0);
        REQUIRE(service.resolve(registry, UnsavedChoice::Discard));
        CHECK(registry.documents().empty());
        CHECK(target.saves == 0);
    }

    TEST_CASE("exit and restart consume the callback only after confirmation")
    {
        bool retry = false;
        SUBCASE("retry saves only remaining dirty documents") { retry = true; }
        SUBCASE("cancel clears the failed request before a new discard") { retry = false; }
        for (auto intent : {DocumentIntent::Exit, DocumentIntent::Restart})
        {
            DocumentState first, second;
            second.saveFails = true;
            DocumentRegistry registry;
            registry.openOrActivate(std::make_unique<MockDocument>("first", first));
            registry.openOrActivate(std::make_unique<MockDocument>("second", second));
            DocumentCloseService service;
            int callbacks = 0;
            auto confirmed = [&] {
                CHECK_FALSE(service.hasRequest());
                ++callbacks;
            };
            service.request(registry, intent, DocumentRegistry::npos, confirmed);
            CHECK(service.intent() == intent);
            CHECK(service.needsConfirmation(registry));
            CHECK_FALSE(service.resolve(registry, UnsavedChoice::Save));
            CHECK(service.hasRequest());
            CHECK_FALSE(service.message().empty());
            CHECK_FALSE(first.dirty);
            CHECK(second.dirty);
            CHECK(callbacks == 0);

            if (retry)
            {
                second.saveFails = false;
                REQUIRE(service.resolve(registry, UnsavedChoice::Save));
                CHECK(second.saves == 2);
            }
            else
            {
                service.resolve(registry, UnsavedChoice::Cancel);
                CHECK_FALSE(service.hasRequest());
                CHECK(service.message().empty());
                CHECK(callbacks == 0);
                service.request(registry, intent, DocumentRegistry::npos, confirmed);
                REQUIRE(service.resolve(registry, UnsavedChoice::Discard));
                CHECK(second.saves == 1);
            }
            CHECK(first.saves == 1);
            CHECK_FALSE(service.resolve(registry, UnsavedChoice::Save));
            CHECK(callbacks == 1);
        }
    }
}
}  // namespace
