#include "../../util.hpp"
#include "widgets.hpp"

using namespace bbxplug::gui::widgets;

void harmonics_editor::draw(const char *id, controller *ctrl,
                            param_id param_base, ImVec2 size) {
    ImDrawList *draw_list = ImGui::GetWindowDrawList();
    ImVec2 ui_origin = ImGui::GetCursorScreenPos();
    ui_origin = ImVec2(floorf(ui_origin.x), floorf(ui_origin.y));

    ImVec2 ui_end = ImVec2(ui_origin.x + size.x, ui_origin.y + size.y);
    ui_end = ImVec2(floorf(ui_end.x), floorf(ui_end.y));

    ImGui::InvisibleButton(id, size, ImGuiButtonFlags_MouseButtonLeft);

    // this display only looks right at one width...
    float last_column_width = 6;
    float column_width = roundf((ui_end.x - ui_origin.x - last_column_width) /
                                (BBXS_HARMONICS_CONTROL_COUNT));

    if (ImGui::IsItemActivated()) {
        memset(active_gestures, 0, sizeof(active_gestures));
    }

    if (ImGui::IsItemActive()) {
        ImVec2 mpos = ImGui::GetMousePos();
        float rel_x = mpos.x - ui_origin.x;

        int i;
        if (rel_x < ui_end.x && rel_x >= ui_end.x - last_column_width) {
            i = BBXS_HARMONICS_CONTROL_COUNT - 1;
        } else {
            i = floorf(rel_x / column_width);
        }

        if (i >= 0 && i < BBXS_HARMONICS_CONTROL_COUNT) {
            if (!active_gestures[i]) {
                active_gestures[i] = true;
                ctrl->param_gesture_begin(param_base + i);
            }

            float value =
                1.f - (mpos.y - ui_origin.y) / (ui_end.y - ui_origin.y);
            ctrl->param_change(param_base + i,
                               roundf(util::clamp(value, 0.f, 1.f) *
                                      BBXS_HARMONICS_CONTROL_MAX));
        }
    }

    if (ImGui::IsItemDeactivated()) {
        for (int i = 0; i < BBXS_HARMONICS_CONTROL_COUNT; i++) {
            if (active_gestures[i]) ctrl->param_gesture_end(param_base + i);

            active_gestures[i] = false;
        }
    }

    ImU32 control_color = ImGui::GetColorU32(ImGuiCol_ButtonActive);
    ImU32 octave_guide_color = ImGui::GetColorU32(ImGuiCol_Button);
    ImU32 fifth_guide_color = ImGui::GetColorU32(ImGuiCol_FrameBg);

    // {
    //     ImVec4 buttonColor = ImGui::GetStyleColorVec4(ImGuiCol_Button);
    //     float h, s, v;
    //     ImGui::ColorConvertRGBtoHSV(buttonColor.x, buttonColor.y,
    //     buttonColor.z, h, s, v); h = fmodf(h + 0.14, 1.0);
    //     ImGui::ColorConvertHSVtoRGB(h, s, v, buttonColor.x, buttonColor.y,
    //     buttonColor.z);

    //     // buttonColor.w = clamp(buttonColor.w + 0.3f, 0.f, 1.f);
    //     octave_guide_color = ImGui::ColorConvertFloat4ToU32(buttonColor);
    // }

    // draw the guides
    static const int octaves[] = {1, 2, 4, 8, 16};
    static const int fifths[] = {3, 6, 12, 24};

    // octaves
    for (int i = 0; i < sizeof(octaves) / sizeof(*octaves); i++) {
        float x = ui_origin.x + column_width * (octaves[i] - 1);
        draw_list->AddRectFilled(ImVec2(x, ui_origin.y),
                                 ImVec2(x + 3, ui_end.y), octave_guide_color);
    }

    // fifths
    for (int i = 0; i < sizeof(fifths) / sizeof(*fifths); i++) {
        float x = ui_origin.x + column_width * (fifths[i] - 1);
        draw_list->AddRectFilled(ImVec2(x, ui_origin.y),
                                 ImVec2(x + 3, ui_end.y), fifth_guide_color);
    }

    for (int i = 0; i < BBXS_HARMONICS_CONTROL_COUNT - 1; i++) {
        float x = ui_origin.x + column_width * i;
        float size =
            (float)ctrl->get_param(param_base + i) / BBXS_HARMONICS_CONTROL_MAX;

        if (size > 0.f) {
            draw_list->AddRectFilled(
                ImVec2(x, floorf((ui_origin.y - ui_end.y) * size + ui_end.y)),
                ImVec2(x + 3, ui_end.y), control_color);
        }
    }

    // last control looks special
    {
        int i = BBXS_HARMONICS_CONTROL_COUNT - 1;
        float x0 = ui_origin.x + column_width * i;
        float size =
            (float)ctrl->get_param(param_base + i) / BBXS_HARMONICS_CONTROL_MAX;

        for (float x = x0; x < ui_end.x; x += 2) {
            draw_list->AddRectFilled(
                ImVec2(x, floorf((ui_origin.y - ui_end.y) * size + ui_end.y)),
                ImVec2(x + 1, floorf(ui_end.y)), control_color);
        }
    }
}