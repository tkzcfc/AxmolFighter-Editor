#include "TestTempDirectory.h"
#include "animation/FrameAnimationEditor.h"
#include "core/EditorContext.h"
#include "document_editors/FrameAnimationDocumentEditor.h"
#include "document_editors/MotionDocumentEditor.h"
#include "documents/AniDocument.h"
#include "documents/MotionDocument.h"
#include "doctest/doctest.h"
#include "imgui.h"
#include "motion/MotionEditor.h"

namespace editor
{
class FrameAnimationEditorSessionTest
{
public:
    static FrameAnimationEditor& instance(FrameAnimationDocumentEditor& adapter) { return adapter.m_editor; }
    static bool hasSession(const FrameAnimationEditor& editor, DocumentId id)
    {
        return editor.m_activeDocumentId == id || editor.m_sessions.contains(id);
    }
    static std::size_t selectedFrame(const FrameAnimationEditor& editor) { return editor.m_session.selectedFrame; }
    static bool playing(const FrameAnimationEditor& editor) { return editor.m_session.playing; }
    static std::size_t revision(const FrameAnimationEditor& editor) { return editor.m_session.seenDocumentRevision; }
    static void setFrameState(FrameAnimationEditor& editor, std::size_t frame, bool isPlaying)
    {
        editor.m_session.selectedFrame = frame;
        editor.m_session.playing = isPlaying;
    }
    static void markDragOwner(FrameAnimationEditor& editor, const AniDocument& owner)
    {
        editor.m_dragOwnerId = owner.documentId();
        editor.m_dragTransactionGeneration = owner.transactionGeneration();
    }
    static bool dragging(const FrameAnimationEditor& editor) { return static_cast<bool>(editor.m_dragOwnerId); }
    static bool beginDrag(FrameAnimationEditor& editor, AniDocument& document, const ImVec2& start, const SceneVec2& offset)
    {
        return editor.beginFrameDrag(document, start, offset);
    }
    static void moveDrag(FrameAnimationEditor& editor, AniDocument& document, const ImVec2& position)
    {
        editor.updateFrameDrag(document, document.animation().frames.front(), position);
    }
    static void releaseDrag(FrameAnimationEditor& editor, AniDocument& document)
    {
        editor.finishFrameDrag(document);
    }
};

class MotionEditorSessionTest
{
public:
    static MotionEditor& instance(MotionDocumentEditor& adapter) { return adapter.m_editor; }
    static bool hasSession(const MotionEditor& editor, DocumentId id)
    {
        return editor.m_activeDocumentId == id || editor.m_sessions.contains(id);
    }
    static void sync(MotionEditor& editor, EditorContext& context, MotionDocument& document)
    {
        editor.update(context, document, 0.0f);
    }
    static void setSelection(MotionEditor& editor, std::string motionName, std::string filter)
    {
        editor.m_session.selectedMotionName = std::move(motionName);
        editor.m_session.motionFilter = std::move(filter);
    }
    static const std::string& selectedMotion(const MotionEditor& editor) { return editor.m_session.selectedMotionName; }
    static const std::string& filter(const MotionEditor& editor) { return editor.m_session.motionFilter; }
};
}  // namespace editor

TEST_CASE("Frame animation editor sessions isolate documents and retain state by ID")
{
    using namespace editor;
    const test::TestTempDirectory files;
    const auto firstPath = files.file("first.ani");
    const auto secondPath = files.file("second.ani");
    std::string message;
    REQUIRE_MESSAGE(AniDocument::createDefaultFile(firstPath, message), message);
    REQUIRE_MESSAGE(AniDocument::createDefaultFile(secondPath, message), message);

    EditorContext context;
    auto firstDocument = std::make_unique<AniDocument>();
    REQUIRE_MESSAGE(firstDocument->open(firstPath), firstDocument->lastError());
    auto* first = static_cast<AniDocument*>(context.documents().openOrActivate(std::move(firstDocument)));
    REQUIRE(first);
    const DocumentId firstId = first->documentId();
    auto secondDocument = std::make_unique<AniDocument>();
    REQUIRE_MESSAGE(secondDocument->open(secondPath), secondDocument->lastError());
    auto* second = static_cast<AniDocument*>(context.documents().openOrActivate(std::move(secondDocument)));
    REQUIRE(second);

    FrameAnimationDocumentEditor adapter;
    auto& editor = FrameAnimationEditorSessionTest::instance(adapter);
    adapter.update(context, *first, 0.0f);
    first->animation().frames.resize(5);
    FrameAnimationEditorSessionTest::setFrameState(editor, 4, true);
    editor.deactivate(context);
    editor.update(context, *second, 0.0f);
    CHECK(FrameAnimationEditorSessionTest::selectedFrame(editor) == 0);
    CHECK_FALSE(FrameAnimationEditorSessionTest::playing(editor));

    FrameAnimationEditorSessionTest::setFrameState(editor, 1, false);
    editor.update(context, *first, 0.0f);
    CHECK(FrameAnimationEditorSessionTest::selectedFrame(editor) == 4);
    CHECK(FrameAnimationEditorSessionTest::playing(editor));

    // In-place reloads keep the identity and therefore keep the editor session.
    REQUIRE_MESSAGE(first->open(firstPath), first->lastError());
    CHECK(first->documentId() == firstId);
    editor.update(context, *first, 0.0f);
    CHECK(FrameAnimationEditorSessionTest::selectedFrame(editor) == 0);
    CHECK_FALSE(FrameAnimationEditorSessionTest::playing(editor));
    CHECK(FrameAnimationEditorSessionTest::revision(editor) == first->revision());
    FrameAnimationEditorSessionTest::setFrameState(editor, 2, true);

    // Closing and reopening the path gets a new identity and no cached state.
    editor.update(context, *second, 0.0f);
    const auto secondId = second->documentId();
    REQUIRE(FrameAnimationEditorSessionTest::hasSession(editor, firstId));
    REQUIRE(context.documents().documents().front()->documentId() == firstId);
    REQUIRE(context.documents().closeDocument(0, message, true));
    adapter.onDocumentClosed(context, firstId);
    CHECK_FALSE(FrameAnimationEditorSessionTest::hasSession(editor, firstId));
    CHECK(FrameAnimationEditorSessionTest::hasSession(editor, secondId));
    auto reopenedDocument = std::make_unique<AniDocument>();
    REQUIRE_MESSAGE(reopenedDocument->open(firstPath), reopenedDocument->lastError());
    auto* reopened = static_cast<AniDocument*>(context.documents().openOrActivate(std::move(reopenedDocument)));
    REQUIRE(reopened);
    CHECK(reopened->documentId() != firstId);
    editor.update(context, *reopened, 0.0f);
    CHECK(FrameAnimationEditorSessionTest::selectedFrame(editor) == 0);
    CHECK_FALSE(FrameAnimationEditorSessionTest::playing(editor));
    const auto reopenedId = reopened->documentId();
    REQUIRE(context.documents().closeDocument(context.documents().activeIndex(), message, true));
    adapter.onDocumentClosed(context, reopenedId);
    CHECK_FALSE(FrameAnimationEditorSessionTest::hasSession(editor, reopenedId));
    CHECK(FrameAnimationEditorSessionTest::hasSession(editor, secondId));
}

TEST_CASE("ANI reload invalidates a frame drag before update or deactivation")
{
    using namespace editor;
    const test::TestTempDirectory files;
    const auto path = files.file("drag-reload.ani");
    std::string message;
    REQUIRE_MESSAGE(AniDocument::createDefaultFile(path, message), message);
    EditorContext context;
    auto source = std::make_unique<AniDocument>();
    REQUIRE_MESSAGE(source->open(path), source->lastError());
    source->animation().frames.emplace_back().path = "saved.png";
    REQUIRE_MESSAGE(source->save(), source->lastError());
    auto& document = static_cast<AniDocument&>(*context.documents().openOrActivate(std::move(source)));
    const auto id = document.documentId();
    FrameAnimationEditor editor;
    document.animation().frames.front().offset.x = 10.0f;
    document.markDirty();
    editor.update(context, document, 0.0f);
    REQUIRE(document.beginEditTransaction());
    FrameAnimationEditorSessionTest::markDragOwner(editor, document);
    document.animation().frames.front().offset.x = 20.0f;
    document.markDirty();
    editor.update(context, document, 0.0f);
    REQUIRE(FrameAnimationEditorSessionTest::dragging(editor));

    REQUIRE_MESSAGE(document.open(path), document.lastError());
    REQUIRE(document.documentId() == id);
    REQUIRE(document.animation().frames.front().offset.x == 0.0f);
    REQUIRE(document.beginEditTransaction());
    document.animation().frames.front().offset.x = 30.0f;
    document.markDirty();
    SUBCASE("same tab receives another update")
    {
        editor.update(context, document, 0.0f);
        CHECK_FALSE(FrameAnimationEditorSessionTest::dragging(editor));
    }
    SUBCASE("deactivation arrives immediately after reload") {}
    editor.deactivate(context);
    CHECK_FALSE(FrameAnimationEditorSessionTest::dragging(editor));
    CHECK(document.animation().frames.front().offset.x == 30.0f);
    CHECK_FALSE(document.canUndo());
    document.commitEditTransaction();
    REQUIRE(document.undo());
    CHECK(document.animation().frames.front().offset.x == 0.0f);
    CHECK_FALSE(document.isDirty());
    CHECK_FALSE(document.canUndo());
}

TEST_CASE("Frame transform drag cancellation is bound to its owner document ID")
{
    using namespace editor;
    const test::TestTempDirectory files;
    const auto animationPath = files.file("drag-owner.ani");
    std::string message;
    REQUIRE_MESSAGE(AniDocument::createDefaultFile(animationPath, message), message);

    EditorContext context;
    auto document = std::make_unique<AniDocument>();
    REQUIRE_MESSAGE(document->open(animationPath), document->lastError());
    auto* owner = static_cast<AniDocument*>(context.documents().openOrActivate(std::move(document)));
    REQUIRE(owner);

    REQUIRE(owner->beginEditTransaction());
    owner->animation().frames.emplace_back();
    FrameAnimationEditor editor;
    editor.update(context, *owner, 0.0f);
    FrameAnimationEditorSessionTest::markDragOwner(editor, *owner);
    const auto nextPath = files.file("drag-next.ani");
    REQUIRE_MESSAGE(AniDocument::createDefaultFile(nextPath, message), message);
    auto nextDocument = std::make_unique<AniDocument>();
    REQUIRE_MESSAGE(nextDocument->open(nextPath), nextDocument->lastError());
    auto* next = static_cast<AniDocument*>(context.documents().openOrActivate(std::move(nextDocument)));
    editor.update(context, *next, 0.0f);
    CHECK(owner->animation().frames.empty());
    CHECK_FALSE(FrameAnimationEditorSessionTest::dragging(editor));

    const DocumentId removedOwnerId = owner->documentId();
    editor.update(context, *owner, 0.0f);
    REQUIRE(owner->beginEditTransaction());
    FrameAnimationEditorSessionTest::markDragOwner(editor, *owner);
    REQUIRE(context.documents().closeDocument(0, message, true));
    auto otherDocument = std::make_unique<AniDocument>();
    REQUIRE_MESSAGE(otherDocument->open(animationPath), otherDocument->lastError());
    auto* other = static_cast<AniDocument*>(context.documents().openOrActivate(std::move(otherDocument)));
    REQUIRE(other);
    REQUIRE(other->beginEditTransaction());
    other->animation().frames.emplace_back();
    editor.update(context, *other, 0.0f);
    CHECK(other->animation().frames.size() == 1);
    CHECK_FALSE(FrameAnimationEditorSessionTest::dragging(editor));
    other->cancelEditTransaction();
}

TEST_CASE("ANI frame drag ownership expires on undo, redo, and cancellation")
{
    using namespace editor;
    const test::TestTempDirectory files;
    const auto path = files.file("drag-history.ani");
    std::string message;
    REQUIRE_MESSAGE(AniDocument::createDefaultFile(path, message), message);
    EditorContext context;
    auto source = std::make_unique<AniDocument>();
    REQUIRE_MESSAGE(source->open(path), source->lastError());
    source->animation().frames.emplace_back().path = "saved.png";
    REQUIRE_MESSAGE(source->save(), source->lastError());
    // Saving preserves undo history. Reload to start with a one-frame checkpoint.
    REQUIRE_MESSAGE(source->open(path), source->lastError());
    REQUIRE(source->animation().frames.size() == 1);
    auto& document = static_cast<AniDocument&>(*context.documents().openOrActivate(std::move(source)));
    FrameAnimationEditor editor;
    editor.update(context, document, 0.0f);

    SUBCASE("a fresh press cannot resume an interrupted frame drag")
    {
        const auto restoreContext = [previous = ImGui::GetCurrentContext()](ImGuiContext* current) {
            ImGui::DestroyContext(current);
            ImGui::SetCurrentContext(previous);
        };
        const std::unique_ptr<ImGuiContext, decltype(restoreContext)> input(ImGui::CreateContext(), restoreContext);
        ImGui::SetCurrentContext(input.get());
        auto& io = ImGui::GetIO();
        io.MouseDown[ImGuiMouseButton_Left] = true;
        REQUIRE(FrameAnimationEditorSessionTest::beginDrag(editor, document, {0.0f, 0.0f},
                                                           document.animation().frames.front().offset));
        FrameAnimationEditorSessionTest::moveDrag(editor, document, {5.0f, 0.0f});
        REQUIRE(document.animation().frames.front().offset.x == doctest::Approx(5.0f));

        SUBCASE("focus lost with the button still down") { io.AppFocusLost = true; }
        SUBCASE("button up without a release event") { io.MouseDown[ImGuiMouseButton_Left] = false; }
        editor.update(context, document, 0.0f);
        CHECK_FALSE(FrameAnimationEditorSessionTest::dragging(editor));
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(0.0f));

        io.AppFocusLost = false;
        io.MouseDown[ImGuiMouseButton_Left] = true;
        io.MouseClicked[ImGuiMouseButton_Left] = true;
        editor.update(context, document, 0.0f);
        FrameAnimationEditorSessionTest::moveDrag(editor, document, {50.0f, 0.0f});
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(0.0f));
        CHECK_FALSE(document.canUndo());
        REQUIRE(FrameAnimationEditorSessionTest::beginDrag(editor, document, {50.0f, 0.0f},
                                                           document.animation().frames.front().offset));
        FrameAnimationEditorSessionTest::moveDrag(editor, document, {52.0f, 0.0f});
        FrameAnimationEditorSessionTest::releaseDrag(editor, document);
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(2.0f));
    }

    SUBCASE("undo during a drag blocks later movement and release")
    {
        document.animation().frames.front().offset.x = 10.0f;
        document.markDirty();
        REQUIRE(FrameAnimationEditorSessionTest::beginDrag(editor, document, {0.0f, 0.0f},
                                                           document.animation().frames.front().offset));
        FrameAnimationEditorSessionTest::moveDrag(editor, document, {5.0f, 0.0f});
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(15.0f));

        REQUIRE(document.undo());
        REQUIRE(document.animation().frames.size() == 1);
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(0.0f));
        FrameAnimationEditorSessionTest::moveDrag(editor, document, {25.0f, 0.0f});
        FrameAnimationEditorSessionTest::releaseDrag(editor, document);
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(0.0f));
        CHECK_FALSE(FrameAnimationEditorSessionTest::dragging(editor));

        REQUIRE(document.beginEditTransaction());
        document.animation().frames.front().offset.x = 4.0f;
        document.markDirty();
        document.commitEditTransaction();
        REQUIRE(document.canUndo());
        REQUIRE(document.undo());
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(0.0f));
        CHECK_FALSE(document.canUndo());
    }

    SUBCASE("redo during a drag blocks later movement and release")
    {
        document.animation().frames.front().offset.x = 10.0f;
        document.markDirty();
        REQUIRE(document.undo());
        REQUIRE(document.canRedo());
        REQUIRE(document.animation().frames.size() == 1);
        REQUIRE(FrameAnimationEditorSessionTest::beginDrag(editor, document, {0.0f, 0.0f},
                                                           document.animation().frames.front().offset));
        FrameAnimationEditorSessionTest::moveDrag(editor, document, {3.0f, 0.0f});
        REQUIRE(document.redo());
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(10.0f));
        FrameAnimationEditorSessionTest::moveDrag(editor, document, {30.0f, 0.0f});
        FrameAnimationEditorSessionTest::releaseDrag(editor, document);
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(10.0f));
        CHECK_FALSE(FrameAnimationEditorSessionTest::dragging(editor));

        REQUIRE(document.beginEditTransaction());
        document.animation().frames.front().offset.x = 20.0f;
        document.markDirty();
        document.commitEditTransaction();
        REQUIRE(document.undo());
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(10.0f));
        REQUIRE(document.undo());
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(0.0f));
    }

    SUBCASE("stale drag release does not cancel a newer transaction")
    {
        document.animation().frames.front().offset.x = 10.0f;
        document.markDirty();
        REQUIRE(FrameAnimationEditorSessionTest::beginDrag(editor, document, {0.0f, 0.0f},
                                                           document.animation().frames.front().offset));
        FrameAnimationEditorSessionTest::moveDrag(editor, document, {5.0f, 0.0f});
        document.cancelEditTransaction();
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(10.0f));

        REQUIRE(document.beginEditTransaction());
        const std::size_t newTransactionGeneration = document.transactionGeneration();
        document.animation().frames.front().offset.x = 30.0f;
        document.markDirty();
        FrameAnimationEditorSessionTest::moveDrag(editor, document, {50.0f, 0.0f});
        FrameAnimationEditorSessionTest::releaseDrag(editor, document);
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(30.0f));
        CHECK(document.isEditTransactionActive(newTransactionGeneration));
        CHECK_FALSE(FrameAnimationEditorSessionTest::dragging(editor));

        document.commitEditTransaction();
        REQUIRE(document.undo());
        CHECK(document.animation().frames.front().offset.x == doctest::Approx(10.0f));
    }
}

TEST_CASE("Motion editor sessions isolate tabs and reset on close and reopen")
{
    using namespace editor;
    const test::TestTempDirectory files;
    const auto firstPath = files.file("first.motion");
    const auto secondPath = files.file("second.motion");
    std::string message;
    REQUIRE_MESSAGE(MotionDocument::createDefaultFile(firstPath, message), message);
    REQUIRE_MESSAGE(MotionDocument::createDefaultFile(secondPath, message), message);

    EditorContext context;
    auto firstDocument = std::make_unique<MotionDocument>();
    REQUIRE_MESSAGE(firstDocument->open(firstPath), firstDocument->lastError());
    firstDocument->data().motions = {{"alpha", {}}, {"beta", {}}};
    REQUIRE_MESSAGE(firstDocument->save(), firstDocument->lastError());
    auto* first = static_cast<MotionDocument*>(context.documents().openOrActivate(std::move(firstDocument)));
    REQUIRE(first);
    const DocumentId firstId = first->documentId();

    auto secondDocument = std::make_unique<MotionDocument>();
    REQUIRE_MESSAGE(secondDocument->open(secondPath), secondDocument->lastError());
    secondDocument->data().motions = {{"gamma", {}}};
    REQUIRE_MESSAGE(secondDocument->save(), secondDocument->lastError());
    auto* second = static_cast<MotionDocument*>(context.documents().openOrActivate(std::move(secondDocument)));
    REQUIRE(second);

    MotionDocumentEditor adapter;
    auto& editor = MotionEditorSessionTest::instance(adapter);
    MotionEditorSessionTest::sync(editor, context, *first);
    MotionEditorSessionTest::setSelection(editor, "beta", "first-filter");

    // Reloading in place leaves the document ID and its selection intact.
    REQUIRE_MESSAGE(first->open(firstPath), first->lastError());
    MotionEditorSessionTest::sync(editor, context, *first);
    CHECK(first->documentId() == firstId);
    CHECK(MotionEditorSessionTest::selectedMotion(editor) == "beta");
    CHECK(MotionEditorSessionTest::filter(editor) == "first-filter");

    MotionEditorSessionTest::sync(editor, context, *second);
    CHECK(MotionEditorSessionTest::selectedMotion(editor) == "gamma");
    MotionEditorSessionTest::setSelection(editor, "gamma", "second-filter");
    editor.deactivate(context);
    MotionEditorSessionTest::sync(editor, context, *first);
    CHECK(MotionEditorSessionTest::selectedMotion(editor) == "beta");
    CHECK(MotionEditorSessionTest::filter(editor) == "first-filter");

    adapter.update(context, *second, 0.0f);
    const auto secondId = second->documentId();
    REQUIRE(MotionEditorSessionTest::hasSession(editor, firstId));
    REQUIRE(context.documents().documents().front()->documentId() == firstId);
    REQUIRE(context.documents().closeDocument(0, message, true));
    adapter.onDocumentClosed(context, firstId);
    CHECK_FALSE(MotionEditorSessionTest::hasSession(editor, firstId));
    CHECK(MotionEditorSessionTest::hasSession(editor, secondId));
    CHECK(MotionEditorSessionTest::filter(editor) == "second-filter");
    auto reopenedDocument = std::make_unique<MotionDocument>();
    REQUIRE_MESSAGE(reopenedDocument->open(firstPath), reopenedDocument->lastError());
    auto* reopened = static_cast<MotionDocument*>(context.documents().openOrActivate(std::move(reopenedDocument)));
    REQUIRE(reopened);
    CHECK(reopened->documentId() != firstId);
    MotionEditorSessionTest::sync(editor, context, *reopened);
    CHECK(MotionEditorSessionTest::selectedMotion(editor) == "alpha");
    CHECK(MotionEditorSessionTest::filter(editor).empty());
    const auto reopenedId = reopened->documentId();
    REQUIRE(context.documents().closeDocument(context.documents().activeIndex(), message, true));
    adapter.onDocumentClosed(context, reopenedId);
    CHECK_FALSE(MotionEditorSessionTest::hasSession(editor, reopenedId));
    CHECK(MotionEditorSessionTest::hasSession(editor, secondId));
}
