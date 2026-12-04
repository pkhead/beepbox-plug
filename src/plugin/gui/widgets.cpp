#define IMGUI_DEFINE_MATH_OPERATORS
#include "widgets.hpp"

namespace bbxplug::gui::widgets {

bool close_button(const char *id) {
    ImVec2 box_size = ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight());
    ImVec2 box_min = ImGui::GetCursorScreenPos();
    ImVec2 box_max = ImVec2(box_min.x + box_size.x, box_min.y + box_size.y);

    ImDrawList *draw_list = ImGui::GetWindowDrawList();

    ImGui::PushID(id);
    bool s = ImGui::Button("##CloseButton", box_size);
    ImGui::PopID();

    ImVec2 cross_center = ImVec2((box_min.x + box_max.x) / 2.f, (box_min.y + box_max.y) / 2.f);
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

} // namespace bbxplug::gui::widgets