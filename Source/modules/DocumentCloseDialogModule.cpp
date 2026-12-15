#include "modules/DocumentCloseDialogModule.h"

#include "core/EditorContext.h"
#include "core/ModalDialogService.h"
#include "framework/documents/DocumentCloseService.h"
#include "imgui.h"

namespace editor
{
namespace
{
constexpr const char* kDialogId = "document.close-unsaved";

void drawError(const std::string& message)
{
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 32.0f);
    ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.35f, 1.0f), "%s", message.c_str());
    ImGui::PopTextWrapPos();
}

void drawPrompt(EditorContext& context)
{
    auto service = context.services().get<DocumentCloseService>();
    if (service->hasRequest())
    {
        switch (service->intent())
        {
        case DocumentIntent::Close:
            ImGui::Text("Save changes to %s before closing?", service->targetName(context.documents()).c_str());
            break;
        case DocumentIntent::Reload:
            ImGui::Text("Save changes to %s before reloading?", service->targetName(context.documents()).c_str());
            break;
        case DocumentIntent::Exit:
            ImGui::TextUnformatted("Save changes to all modified documents before exiting?");
            break;
        case DocumentIntent::Restart:
            ImGui::TextUnformatted("Save changes to all modified documents before restarting?");
            break;
        case DocumentIntent::ApplyWorkspace:
            ImGui::TextUnformatted("Save changes to all modified documents before applying workspace changes?");
            break;
        }
    }

    if (!service->message().empty())
        drawError(service->message());
}

ModalDialogService::ButtonCallback choose(UnsavedChoice choice)
{
    return [choice](EditorContext& context) {
        auto service = context.services().get<DocumentCloseService>();
        return !service->hasRequest() || service->resolve(context.documents(), choice);
    };
}
}  // namespace

void DocumentCloseDialogModule::onAttach(EditorContext&) {}

void DocumentCloseDialogModule::onDetach(EditorContext&) {}

void DocumentCloseDialogModule::onUpdate(EditorContext&, float) {}

void DocumentCloseDialogModule::onImGuiRender(EditorContext& context)
{
    auto service = context.services().get<DocumentCloseService>();
    if (!service || !service->hasRequest())
        return;

    auto modal = context.services().get<ModalDialogService>();
    if (!modal || modal->hasDialog())
        return;

    auto& documents = context.documents();
    if (service->message().empty() && !service->needsConfirmation(documents) &&
        service->resolve(documents, UnsavedChoice::Save))
        return;

    if (!service->message().empty())
    {
        modal->open(kDialogId, "Document Error", [message = service->message()](EditorContext&) { drawError(message); },
                    {{"Close", choose(UnsavedChoice::Cancel)}});
        return;
    }

    modal->open(kDialogId, "Unsaved Document", drawPrompt,
                {{"Save", choose(UnsavedChoice::Save)},
                 {"Discard", choose(UnsavedChoice::Discard)},
                 {"Cancel", choose(UnsavedChoice::Cancel)}});
}
}  // namespace editor
