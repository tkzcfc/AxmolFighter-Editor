#pragma once

#include "framework/documents/DocumentEditHistory.h"
#include "framework/documents/DocumentGenMeta.h"
#include "framework/documents/IEditorDocument.h"
#include "motion/MotionTypes.h"

#include <filesystem>
#include <string>

namespace editor
{
class MotionDocument final : public IEditorDocument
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

    MotionData& data();
    const MotionData& data() const;
    bool beginEditTransaction();
    void commitEditTransaction();
    void cancelEditTransaction();
    void markDirty();
    std::size_t revision() const;
    const DocumentGenMeta& genMeta() const;

private:
    bool loadFromJson(const std::string& json);
    std::string toJson() const;
    void sortMotionsByName();

    std::filesystem::path m_path;
    MotionData m_data;
    MotionData m_savedData;
    DocumentEditHistory<MotionData> m_history;
    DocumentGenMeta m_genMeta;
    std::string m_lastError;
};
}  // namespace editor
