#define IMGUI_DEFINE_MATH_OPERATORS
#include "imguix.hpp"

#include <beepbox_synth.h>
#include <imgui/imgui.h>

namespace bbxplug::gui::imguix {

bool close_button(const char *id) {
    ImVec2 box_size = ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight());
    ImVec2 box_min = ImGui::GetCursorScreenPos();
    ImVec2 box_max = ImVec2(box_min.x + box_size.x, box_min.y + box_size.y);

    ImDrawList *draw_list = ImGui::GetWindowDrawList();

    ImGui::PushID(id);
    bool s = ImGui::Button("##CloseButton", box_size);
    ImGui::PopID();

    ImVec2 cross_center =
        ImVec2((box_min.x + box_max.x) / 2.f, (box_min.y + box_max.y) / 2.f);
    const float cross_extent = ImGui::GetFontSize() * 0.5f * 0.7071f - 1.0f;
    ImVec2 frame_padding = ImGui::GetStyle().FramePadding;

    draw_list->AddLine(cross_center + ImVec2(-cross_extent, -cross_extent),
                       cross_center + ImVec2(+cross_extent, +cross_extent),
                       ImGui::GetColorU32(ImGuiCol_Text));
    draw_list->AddLine(cross_center + ImVec2(+cross_extent, -cross_extent),
                       cross_center + ImVec2(-cross_extent, +cross_extent),
                       ImGui::GetColorU32(ImGuiCol_Text));

    return s;
}

void same_line_right_col() {
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetFontSize() * 7.f);
}

bool small_arrow_button(const char *id, ImGuiDir dir) {
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, 0.f));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
    bool s = ImGui::ArrowButton(id, dir);
    ImGui::PopStyleVar();
    return s;
}

void centered_text(const char *text) {
    ImGui::AlignTextToFramePadding();
    ImGui::SetCursorPosX(
        (ImGui::GetWindowContentRegionMax().x - ImGui::CalcTextSize(text).x) /
        2.f);
    ImGui::Text("%s", text);
}

void draw_dashed_h_line(ImDrawList *draw_list, float start_x, float end_x,
                        float y, float segment_width, float spacing,
                        ImU32 col) {
    if (end_x < start_x) {
        float temp = start_x;
        start_x = end_x;
        end_x = temp;
    }

    // int segmentCount = (int)ceilf((end_x - start_x) / (segment_width +
    // spacing)); float x = start_x; for (int i = 0; i < segmentCount; i++) {
    for (float x = start_x; x <= end_x; x += segment_width + spacing) {
        float segment_end_x = x + segment_width;
        if (segment_end_x > end_x) segment_end_x = end_x;

        draw_list->AddLine(ImVec2(x, y), ImVec2(segment_end_x, y), col);
        // x += segment_width + spacing;
    }
}

} // namespace bbxplug::gui::imguix