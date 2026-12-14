#pragma once

#include "animation/AnimationTypes.h"
#include "framework/documents/DocumentEditHistory.h"
#include "framework/documents/DocumentGenMeta.h"
#include "framework/documents/IEditorDocument.h"

#include <string>

namespace editor
{
class AniDocument final : public IEditorDocument
{
public:
    bool open(const std::filesystem::path& path) override;
    bool save() override;
    bool isDirty() const override;
    std::string getDisplayName() const override;
    const std::filesystem::path& path() const override;
    std::string lastError() const override;
    bool canUndo() const override;
    bool undo() override;
    bool canRedo() const override;
    bool redo() override;

    static bool createDefaultFile(const std::filesystem::path& path, std::string& message);

    FrameAnimationData& animation();
    const FrameAnimationData& animation() const;
    bool resolveTemplatePath(const std::string& templatePath, std::string& resolvedPath, std::string& error) const;
    bool resolveTemplatePath(const std::string& templatePath,
                             const AnimationPreviewVariables& variables,
                             std::string& resolvedPath,
                             std::string& error) const;
    bool duplicateFrame(std::size_t frameIndex);
    bool beginEditTransaction();
    void commitEditTransaction();
    void cancelEditTransaction();
    void markDirty();
    std::size_t revision() const;
    std::size_t loadGeneration() const { return m_history.loadGeneration(); }
    std::size_t transactionGeneration() const { return m_history.transactionGeneration(); }
    bool isEditTransactionActive(std::size_t generation) const { return m_history.isEditTransactionActive(generation); }
    const DocumentGenMeta& genMeta() const;

private:
    bool loadFromJson(const std::string& json);
    std::string toJson() const;

    std::filesystem::path m_path;
    FrameAnimationData m_animation;
    std::string m_lastError;
    FrameAnimationData m_savedAnimation;
    DocumentEditHistory<FrameAnimationData> m_history;
    DocumentGenMeta m_genMeta;
};
}  // namespace editor
