#pragma once

#include "features/combat/domain/CombatBoxTypes.h"
#include "framework/documents/DocumentEditHistory.h"
#include "framework/documents/DocumentGenMeta.h"
#include "framework/documents/IEditorDocument.h"

#include <filesystem>
#include <string>

namespace editor
{
class BoxDocument final : public IEditorDocument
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

    BoxData& data();
    const BoxData& data() const;
    bool beginEditTransaction();
    void commitEditTransaction();
    void cancelEditTransaction();
    void markDirty();
    void normalizeKeys();
    void normalizeToDuration();
    std::size_t revision() const;
    std::size_t loadGeneration() const { return m_history.loadGeneration(); }
    std::size_t transactionGeneration() const { return m_history.transactionGeneration(); }
    const DocumentGenMeta& genMeta() const;

private:
    bool loadFromJson(const std::string& json);
    std::string toJson() const;

    std::filesystem::path m_path;
    BoxData m_data;
    BoxData m_savedData;
    DocumentEditHistory<BoxData> m_history;
    DocumentGenMeta m_genMeta;
    std::string m_lastError;
};
}  // namespace editor
