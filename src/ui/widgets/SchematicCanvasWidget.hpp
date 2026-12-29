#pragma once

#include "vision/SchematicBuilder.hpp"
#include <imgui.h>

namespace mahdi::ui::widgets {

class SchematicCanvasWidget {
public:
    void Render(const char* id,
                ImVec2 size,
                vision::SchematicBuilder& builder,
                int& io_selected_node_idx);

    void ResetView() { zoom_ = 1.0f; pan_ = ImVec2(20.0f, 20.0f); }

private:
    float zoom_ = 1.0f;
    ImVec2 pan_{20.0f, 20.0f};
    int dragging_node_ = -1;
};

} // namespace mahdi::ui::widgets
