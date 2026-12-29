#pragma once

#include <imgui.h>

namespace mahdi::ui {

struct LabPalette {
    static constexpr ImVec4 BgCanvas       = ImVec4(0.043f, 0.059f, 0.078f, 1.0f); // #0B0F14
    static constexpr ImVec4 BgPanel        = ImVec4(0.075f, 0.102f, 0.133f, 1.0f); // #131A22
    static constexpr ImVec4 BgElevated     = ImVec4(0.094f, 0.133f, 0.180f, 1.0f); // #18222E
    static constexpr ImVec4 BorderSubtle   = ImVec4(0.137f, 0.188f, 0.251f, 1.0f); // #233040
    static constexpr ImVec4 TextPrimary    = ImVec4(0.902f, 0.929f, 0.953f, 1.0f); // #E6EDF3
    static constexpr ImVec4 TextMuted      = ImVec4(0.545f, 0.608f, 0.706f, 1.0f); // #8B9BB4

    static constexpr ImVec4 MeasuredTeal   = ImVec4(0.000f, 0.824f, 0.627f, 1.0f); // #00D2A0
    static constexpr ImVec4 VerifiedBlue   = ImVec4(0.231f, 0.510f, 0.965f, 1.0f); // #3B82F6
    static constexpr ImVec4 InferredAmber  = ImVec4(0.961f, 0.620f, 0.043f, 1.0f); // #F59E0B
    static constexpr ImVec4 UnknownSlate   = ImVec4(0.392f, 0.455f, 0.545f, 1.0f); // #64748B
    static constexpr ImVec4 CriticalRed    = ImVec4(0.937f, 0.267f, 0.267f, 1.0f); // #EF4444
};

class Theme {
public:
    static void ApplyLabTheme(float ui_scale = 1.0f);
    static void LoadLabFonts(float ui_scale = 1.0f);
    static ImFont* MonoFont();
};

} // namespace mahdi::ui
