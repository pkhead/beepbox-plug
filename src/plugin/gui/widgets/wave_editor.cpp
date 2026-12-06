#include "../../util.hpp"
#include "widgets.hpp"

namespace bbxplug::gui::widgets {

bool draw_wave_editor(const char *id, int8_t *wave, size_t wave_length,
                      float ui_width, float ui_height_scale) {
    ImVec2 ui_size(ui_width, ui_width * 0.4f * ui_height_scale);

    ImDrawList *draw_list = ImGui::GetWindowDrawList();
    ImVec2 ui_origin = ImGui::GetCursorScreenPos();
    ui_origin = ImVec2(floorf(ui_origin.x), floorf(ui_origin.y));

    ImVec2 ui_end = ImVec2(ui_origin.x + ui_size.x, ui_origin.y + ui_size.y);
    ui_end = ImVec2(floorf(ui_end.x), floorf(ui_end.y));

    ui_size = ImVec2(ui_end.x - ui_origin.x, ui_end.y - ui_origin.y);
    ImGui::InvisibleButton(id, ui_size, ImGuiButtonFlags_MouseButtonLeft);

    constexpr int SMP_RANGE = BBXS_CUSTOM_CHIP_SAMPLE_RANGE;

    // draw border
    draw_list->AddRect(ImVec2(ui_origin.x - 1, ui_origin.y - 1),
                       ImVec2(ui_end.x + 1, ui_end.y + 1),
                       ImGui::GetColorU32(ImGuiCol_Border));
    // draw center line
    float center_y = floorf((ui_origin.y + ui_end.y) / 2.0f + 0.5);
    draw_list->AddLine(ImVec2(ui_origin.x - 1, center_y),
                       ImVec2(ui_end.x + 1, center_y),
                       ImGui::GetColorU32(ImGuiCol_Border));

    // draw wave
    // clang-format off
    const auto calc_pos_x_frac = [&](int x) {
        return (float)x / wave_length;
    };
    const auto calc_pos_y_frac = [&](int y) {
        return ((float)y + SMP_RANGE) / (SMP_RANGE * 2);
    };
    // clang-format on

    ImU32 dot_color = ImGui::GetColorU32(ImGuiCol_ButtonActive);

    float height_ofs = 4.0f;
    for (int i = 0; i < wave_length; ++i) {
        int smp = wave[i];

        // calculate rect X bounds
        float min_x = calc_pos_x_frac(i) * ui_size.x;
        float max_x = calc_pos_x_frac(i + 1) * ui_size.x;
        min_x = floorf(min_x);
        max_x = ceilf(max_x);

        // calculate rect Y bounds
        float min_y = calc_pos_y_frac(smp) * (ui_size.y - height_ofs);
        min_y = floorf(min_y);
        float max_y = min_y + 4.0f;

        min_x += ui_origin.x;
        max_x += ui_origin.x;
        min_y += ui_origin.y;
        max_y += ui_origin.y;

        assert(max_x > min_x);
        assert(max_y > min_y);

        // draw the rectangle
        draw_list->AddRectFilled(ImVec2(min_x, min_y), ImVec2(max_x, max_y),
                                 dot_color);
    }

    // mouse input
    bool changed = false;

    if (ImGui::IsItemActive()) {
        ImVec2 mouse_pos = ImGui::GetMousePos();
        mouse_pos.x = mouse_pos.x - ui_origin.x;
        mouse_pos.y = mouse_pos.y - ui_origin.y;

        int pos_x = (int)((mouse_pos.x / ui_size.x) * wave_length + 0.5);
        int pos_y = (int)((mouse_pos.y / ui_size.y) * (SMP_RANGE * 2) + 0.5);

        if (pos_x >= 0 && pos_x < wave_length) {
            pos_y = util::clamp(pos_y, 0, SMP_RANGE * 2);
            int8_t new_val = (int8_t)(pos_y - SMP_RANGE);

            if (wave[pos_x] != new_val) {
                wave[pos_x] = new_val;
                changed = true;
            }
        }
    }

    return changed;
}

} // namespace bbxplug::gui::widgets