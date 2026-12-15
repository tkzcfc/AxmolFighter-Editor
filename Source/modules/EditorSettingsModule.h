#pragma once

#include "modules/IEditorModule.h"
#include "scene/SceneTypes.h"

#include <memory>
#include <string>
#include <vector>

namespace workspace
{
class Workspace;
}

namespace editor
{
class EditorSettingsModule final : public IEditorModule
{
public:
    void onAttach(EditorContext& context) override;
    void onDetach(EditorContext& context) override;
    void onUpdate(EditorContext& context, float deltaTime) override;
    void onImGuiRender(EditorContext& context) override;

private:
    enum class Category
    {
        Workspace,
        Editor,
        ContentView,
        SceneDefaults,
    };

    struct MountDraft
    {
        std::string id;
        std::string directory;
        std::string point;
        bool writable = false;
    };

    void drawWorkspace(EditorContext& context);
    bool drawMountList();
    void setMounts(const workspace::Workspace& source);
    void resetToProject();
    void requestWorkspaceApply(EditorContext& context);

    std::weak_ptr<const workspace::Workspace> m_workspaceSnapshot;
    std::vector<MountDraft> m_mounts;
    std::string m_editorFontPathInput;
    std::shared_ptr<std::string> m_workspaceError = std::make_shared<std::string>();
    std::string m_editorStatusMessage;
    std::string m_contentViewStatusMessage;
    std::string m_sceneDefaultsStatusMessage;
    SceneColor m_objectNoteColor;
    SceneColor m_objectNoteOutlineColor;
    SceneColor m_shapeFillColor;
    SceneColor m_shapeStrokeColor;
    float m_editorFontSizeInput = 16.0f;
    float m_objectNoteFontSizeInput = 16.0f;
    float m_objectNoteOutlineSizeInput = 2.0f;
    bool m_objectNoteOutlineEnabledInput = true;
    bool m_workspaceChanged = false;
    bool m_scrollToNewMount = false;
    bool m_editorFontInitialized = false;
    bool m_sceneDefaultsInitialized = false;
    Category m_selectedCategory = Category::Workspace;
};
}  // namespace editor
