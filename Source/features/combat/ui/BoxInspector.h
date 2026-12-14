#pragma once

#include <string>

namespace editor
{
class BoxDocument;
class EditorContext;

class BoxInspector
{
public:
    void draw(EditorContext& context, BoxDocument& document);
    void reset();

private:
    void drawBoxProperties(BoxDocument& document, int trackIndex, int keyIndex);
    bool beginPropertyEdit(BoxDocument& document, const char* key);
    void finishPropertyEdit(BoxDocument& document, const char* key, bool prepared, bool changed);

    std::string m_activePropertyEdit;
    int m_shiftKeysMs = 0;
};
}  // namespace editor
