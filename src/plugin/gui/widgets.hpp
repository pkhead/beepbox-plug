#pragma once
#include <imgui/imgui.h>

namespace bbxplug::gui::widgets {
void same_line_right_col();
bool close_button(const char *id);
bool small_arrow_button(const char *id, ImGuiDir dir);
} // namespace bbxplug::gui::widgets