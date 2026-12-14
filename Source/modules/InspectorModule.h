#pragma once

#include "modules/PanelModule.h"

namespace editor
{
class InspectorModule : public PanelModule
{
public:
    InspectorModule();

private:
    void drawContent(EditorContext& context) override;
};
}  // namespace editor
