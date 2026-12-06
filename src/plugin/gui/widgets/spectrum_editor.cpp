#include "../../util.hpp"
#include "widgets.hpp"

using namespace bbxplug::gui::widgets;

void spectrum_editor::draw(const char *id, controller *ctrl,
                           param_id param_base, ImVec2 size) {
    ImDrawList *draw_list = ImGui::GetWindowDrawList();
    ImVec2 ui_origin = ImGui::GetCursorScreenPos();
    ui_origin = ImVec2(floorf(ui_origin.x), floorf(ui_origin.y));

    ImVec2 ui_end = ImVec2(ui_origin.x + size.x, ui_origin.y + size.y);
    ui_end = ImVec2(floorf(ui_end.x), floorf(ui_end.y));

    ImGui::InvisibleButton(id, size, ImGuiButtonFlags_MouseButtonLeft);

    constexpr int draw_height_count = BBXS_SPECTRUM_CONTROL_COUNT + 3;
    float control_width = (ui_end.x - ui_origin.x) / (draw_height_count - 1);

    // editing
    if (ImGui::IsItemActive()) {
        float left = ui_origin.x + control_width;
        float right = ui_end.x - control_width * 2;
        const ImVec2 mpos = ImGui::GetMousePos();

        int ctl_index = (int)round((mpos.x - left) / (right - left) *
                                   BBXS_SPECTRUM_CONTROL_COUNT);
        ctl_index = util::clamp(ctl_index, 0, BBXS_SPECTRUM_CONTROL_COUNT - 1);

        int val = (int)round(
            (1.f - (mpos.y - ui_origin.y) / (ui_end.y - ui_origin.y)) *
            BBXS_SPECTRUM_CONTROL_MAX);
        val = util::clamp(val, 0, BBXS_SPECTRUM_CONTROL_MAX);

        if (!active_gestures[ctl_index]) {
            active_gestures[ctl_index] = true;
            ctrl->param_gesture_begin(param_base + ctl_index);
        }

        ctrl->param_change(param_base + ctl_index, (double)val);
    }

    if (ImGui::IsItemDeactivated()) {
        for (int i = 0; i < BBXS_SPECTRUM_CONTROL_COUNT; ++i) {
            if (active_gestures[i]) {
                ctrl->param_gesture_end(param_base + i);
                active_gestures[i] = false;
            }
        }
    }

    // rendering
    // clip rect is necessary because line joining might make geometry that goes
    // outside of the widget bounds
    draw_list->PushClipRect(ui_origin, ui_end, true);

    float draw_heights[draw_height_count];
    draw_heights[0] = 0.f;

    for (uint32_t i = 0; i < BBXS_SPECTRUM_CONTROL_COUNT; ++i) {
        draw_heights[i + 1] =
            ctrl->get_param(param_base + i) / BBXS_SPECTRUM_CONTROL_MAX;
    }

    draw_heights[BBXS_SPECTRUM_CONTROL_COUNT + 1] =
        draw_heights[BBXS_SPECTRUM_CONTROL_COUNT];

    draw_heights[BBXS_SPECTRUM_CONTROL_COUNT + 2] =
        draw_heights[BBXS_SPECTRUM_CONTROL_COUNT];

    float height = ui_end.y - ui_origin.y;

    ImU32 octave_guide_color = ImGui::GetColorU32(ImGuiCol_Button);
    ImU32 fifth_guide_color = ImGui::GetColorU32(ImGuiCol_FrameBg);

    constexpr int octaves[] = {0, 7, 14, 21, 28};
    constexpr int fifths[] = {4, 11, 18, 25};

    // draw harmonics guides
    for (int i : octaves) {
        float x = roundf(ui_origin.x + (i + 1) * control_width);
        draw_list->AddRectFilled(ImVec2(x - 1, ui_origin.y),
                                 ImVec2(x + 1, ui_end.y), octave_guide_color);
    }

    for (int i : fifths) {
        float x = roundf(ui_origin.x + (i + 1) * control_width);
        draw_list->AddRectFilled(ImVec2(x - 1, ui_origin.y),
                                 ImVec2(x + 1, ui_end.y), fifth_guide_color);
    }

    // draw fill
    ImU32 fill_color = ImGui::GetColorU32(ImGuiCol_Header);
    for (int i = 1; i < draw_height_count; ++i) {
        // empty spot
        if (draw_heights[i - 1] == 0.f && draw_heights[i] == 0.f) continue;

        float x0 = roundf(ui_origin.x + (i - 1) * control_width);
        float x1 = roundf(ui_origin.x + i * control_width);

        float y0 = roundf(draw_heights[i - 1] * -height + ui_end.y);
        float y1 = roundf(draw_heights[i] * -height + ui_end.y);

        // rising triangle
        if (y0 == ui_end.y) {
            draw_list->AddTriangleFilled(ImVec2(x0, y0), ImVec2(x1, y1),
                                         ImVec2(x1, ui_end.y), fill_color);

            // falling triangle
        } else if (y1 == ui_end.y) {
            draw_list->AddTriangleFilled(ImVec2(x0, y0), ImVec2(x1, y1),
                                         ImVec2(x0, ui_end.y), fill_color);

            // quad
        } else {
            draw_list->AddQuadFilled(ImVec2(x0, y0), ImVec2(x1, y1),
                                     ImVec2(x1, ui_end.y), ImVec2(x0, ui_end.y),
                                     fill_color);
        }
    }

    // draw outline
    bool is_path_active = false;
    ImU32 outline_color = ImGui::GetColorU32(ImGuiCol_ButtonHovered);
    for (int i = 1; i < draw_height_count; ++i) {
        // empty spot
        if (draw_heights[i - 1] == 0.f && draw_heights[i] == 0.f) {
            if (is_path_active) {
                draw_list->PathStroke(outline_color, 0, 2.f);
                is_path_active = false;
            }

            // draw line
        } else {
            float x0 = roundf(ui_origin.x + (i - 1) * control_width);
            float x1 = roundf(ui_origin.x + i * control_width);

            float y0 = roundf(draw_heights[i - 1] * -height + ui_end.y);
            float y1 = roundf(draw_heights[i] * -height + ui_end.y);

            if (!is_path_active) {
                draw_list->PathLineTo(ImVec2(x0, y0));
                is_path_active = true;
            }

            draw_list->PathLineTo(ImVec2(x1, y1));
        }
    }

    if (is_path_active) {
        draw_list->PathStroke(outline_color, 0, 2.f);
        is_path_active = false;
    }

    // draw arrow on rightmost side
    if (draw_heights[draw_height_count - 1] > 0.f) {
        float x = roundf(ui_origin.x + (draw_height_count - 1) * control_width);
        float y =
            roundf(draw_heights[draw_height_count - 1] * -height + ui_end.y);

        draw_list->AddTriangleFilled(ImVec2(x, y), ImVec2(x - 4, y + 4),
                                     ImVec2(x - 4, y - 4), outline_color);
    }

    draw_list->PopClipRect();
}