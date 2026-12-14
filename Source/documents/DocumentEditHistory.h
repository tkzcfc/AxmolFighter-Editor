#pragma once

#include <cstddef>
#include <utility>
#include <vector>

namespace editor
{
template <typename T>
class DocumentEditHistory
{
public:
    enum class TransactionOnLoad { Discard, Preserve };

    void resetAfterLoad(const T& data, TransactionOnLoad transaction = TransactionOnLoad::Discard)
    {
        m_undoCheckpoint = data;
        m_undoStack.clear();
        m_redoStack.clear();
        if (transaction == TransactionOnLoad::Discard)
            m_editTransactionActive = false;
        ++m_revision;
    }

    bool canUndo() const { return !m_undoStack.empty(); }
    bool canRedo() const { return !m_redoStack.empty(); }
    bool undo(T& data) { return restore(data, m_undoStack, m_redoStack); }
    bool redo(T& data) { return restore(data, m_redoStack, m_undoStack); }
    std::size_t revision() const { return m_revision; }

    bool beginEditTransaction(const T& data)
    {
        if (m_editTransactionActive)
            return false;
        m_transactionSnapshot = data;
        m_editTransactionActive = true;
        return true;
    }

    void commitEditTransaction(const T& data)
    {
        if (!m_editTransactionActive)
            return;
        if (data != m_transactionSnapshot)
            recordEdit(m_transactionSnapshot, data);
        m_editTransactionActive = false;
    }

    void cancelEditTransaction(T& data)
    {
        if (!m_editTransactionActive)
            return;
        data = m_transactionSnapshot;
        m_undoCheckpoint = data;
        m_editTransactionActive = false;
        ++m_revision;
    }

    void markDirty(const T& data)
    {
        if (m_editTransactionActive)
        {
            ++m_revision;
            return;
        }
        if (data == m_undoCheckpoint)
            return;
        recordEdit(m_undoCheckpoint, data);
    }

private:
    bool restore(T& data, std::vector<T>& source, std::vector<T>& destination)
    {
        // An undo or redo request cancels a pending edit even when the stack is empty.
        cancelEditTransaction(data);
        if (source.empty())
            return false;
        destination.push_back(data);
        data = std::move(source.back());
        source.pop_back();
        m_undoCheckpoint = data;
        ++m_revision;
        return true;
    }

    void recordEdit(const T& snapshot, const T& data)
    {
        constexpr std::size_t kMaxUndoEntries = 100;
        if (m_undoStack.size() >= kMaxUndoEntries)
            m_undoStack.erase(m_undoStack.begin());
        m_undoStack.push_back(snapshot);
        m_redoStack.clear();
        m_undoCheckpoint = data;
        ++m_revision;
    }

    T m_undoCheckpoint;
    T m_transactionSnapshot;
    std::vector<T> m_undoStack;
    std::vector<T> m_redoStack;
    bool m_editTransactionActive = false;
    std::size_t m_revision = 0;
};
}  // namespace editor
