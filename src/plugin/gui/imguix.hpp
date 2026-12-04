#pragma once
#include <beepbox_synth.h>
#include <imgui/imgui.h>

// ImGui extras
namespace bbxplug::gui::imguix {

void same_line_right_col();
bool close_button(const char *id);
bool small_arrow_button(const char *id, ImGuiDir dir);
void centered_text(const char *txt);
void draw_dashed_h_line(ImDrawList *draw_list, float start_x, float end_x,
                        float y, float segment_width, float spacing, ImU32 col);

} // namespace bbxplug::gui::imguix