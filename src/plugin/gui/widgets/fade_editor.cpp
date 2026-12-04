#include "../../util.hpp"
#include "widgets.hpp"

namespace bbxplug::gui::widgets {

void fade_editor::draw(const char *id, controller *ctrl, ImVec2 size) {
    ImDrawList *draw_list = ImGui::GetWindowDrawList();
    ImVec2 ui_origin = ImGui::GetCursorScreenPos();
    ImVec2 ui_end = ImVec2(ui_origin.x + size.x, ui_origin.y + size.y);

    constexpr int FADE_IN_MAX = 9;
    constexpr int FADE_OUT_MAX = 6;
    constexpr int FADE_OUT_MIN = -4;

    const int steps = FADE_OUT_MAX - FADE_OUT_MIN + FADE_IN_MAX + 2;
    const float pixels_per_step = size.x / steps;

    const param_id pid_fade_in = BBXPLUG_GSYNPARAM(FADE_IN);
    const param_id pid_fade_out = BBXPLUG_GSYNPARAM(FADE_OUT);
    const float fade_in_val =  (float) ctrl->get_param(pid_fade_in);
    const float fade_out_val = (float) ctrl->get_param(pid_fade_out);

    float fade_in_x = ui_origin.x + pixels_per_step * fade_in_val;
    float fade_out_rest_x = ui_end.x - pixels_per_step * FADE_OUT_MAX;
    float fade_out_x = fade_out_rest_x + pixels_per_step * fade_out_val;

    ImU32 bar_color = ImGui::GetColorU32(ImGuiCol_ButtonHovered);
    ImU32 graph_color = ImGui::GetColorU32(ImGuiCol_Header);

    // draw "graph"
    {
        // fade in triangle
        if (fade_in_val > 0) {
            draw_list->AddTriangleFilled(
                ImVec2(fade_in_x, ui_origin.y),
                ImVec2(fade_in_x, ui_end.y),
                ImVec2(ui_origin.x, ui_end.y),
                graph_color
            );
        }

        // the rect inbetween fade in and fade out
        draw_list->AddRectFilled(
            ImVec2(fade_in_x, ui_origin.y),
            ImVec2(util::min(fade_out_x, fade_out_rest_x), ui_end.y),
            graph_color
        );

        // fade out triangle
        if (fade_out_val > 0) {
            draw_list->AddTriangleFilled(
                ImVec2(fade_out_rest_x, ui_origin.y),
                ImVec2(fade_out_x, ui_end.y),
                ImVec2(fade_out_rest_x, ui_end.y),
                graph_color
            );
        } else if (fade_out_val < 0) {
            draw_list->AddTriangleFilled(
                ImVec2(fade_out_x, ui_origin.y),
                ImVec2(fade_out_rest_x, ui_end.y),
                ImVec2(fade_out_x, ui_end.y),
                graph_color
            );
        }
    }

    // draw fade in bar
    draw_list->AddRectFilled(
        ImVec2(fade_in_x, ui_origin.y),
        ImVec2(fade_in_x + 2.f, ui_end.y),
        bar_color
    );

    // draw dashed line for fade out rest bar
    constexpr float dash_height = 4.f;
    constexpr float dash_space_height = 3.f;
    int i = 0;
    for (float y = ui_origin.y; y < ui_end.y;) {
        if (i++ % 2 == 0) {
            float endY = util::clamp(y + dash_height, ui_origin.y, ui_end.y);
            draw_list->AddRectFilled(
                ImVec2(fade_out_rest_x - 1.f, y),
                ImVec2(fade_out_rest_x, endY),
                bar_color
            );

            y += dash_height;
        } else {
            y += dash_space_height;
        }
    }

    // draw fade out bar
    draw_list->AddRectFilled(
        ImVec2(fade_out_x - 2.f, ui_origin.y),
        ImVec2(fade_out_x, ui_end.y),
        bar_color
    );

    // ui controls
    ImGui::InvisibleButton(id, size);

    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }

    if (ImGui::IsItemActivated()) {
        float center_x = ui_origin.x + pixels_per_step * (FADE_IN_MAX + 1);
        float mouse_x = ImGui::GetMousePos().x;

        if (mouse_x < center_x) {
            fade_drag_mode = 1;
            fade_drag_init = ctrl->get_param(pid_fade_in);
            ctrl->param_gesture_begin(pid_fade_in);
        } else {
            fade_drag_mode = 2;
            fade_drag_init = ctrl->get_param(pid_fade_out);
            ctrl->param_gesture_begin(pid_fade_out);
        }
    }

    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        float drag_x = ImGui::GetMouseDragDelta().x;

        double pos = fade_drag_init + (int)(drag_x / pixels_per_step);

        if (fade_drag_mode == 1) {
            double new_value = util::clamp(pos, 0.0, (double)FADE_IN_MAX);

            if (new_value != ctrl->get_param(pid_fade_in))
                ctrl->param_change(pid_fade_in, new_value);
        } else if (fade_drag_mode == 2) {
            double new_value = util::clamp(pos, (double)FADE_OUT_MIN, (double)FADE_OUT_MAX);

            if (new_value != ctrl->get_param(pid_fade_out))
                ctrl->param_change(pid_fade_out, new_value);
        }
    }

    if (ImGui::IsItemDeactivated()) {
        if (fade_drag_mode == 1) {
            ctrl->param_gesture_end(pid_fade_in);
        } else if (fade_drag_mode == 2) {
            ctrl->param_gesture_end(pid_fade_out);
        }
    }
}

}