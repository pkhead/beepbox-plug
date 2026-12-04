#include <imgui/imgui.h>

#include "../../params.hpp"
#include "../../util.hpp"
#include "widgets.hpp"

#define FILTER_TYPE(BASE, CONTROL_IDX) ((BASE) + (CONTROL_IDX) * 3)
#define FILTER_FREQ(BASE, CONTROL_IDX) ((BASE) + (CONTROL_IDX) * 3 + 1)
#define FILTER_GAIN(BASE, CONTROL_IDX) ((BASE) + (CONTROL_IDX) * 3 + 2)
#define GET_FILTER_TYPE(CONTROLLER, BASE, CONTROL_IDX)                         \
    (bbxs_filter_type_e)(                                                      \
        (CONTROLLER)->get_param(FILTER_TYPE(BASE, CONTROL_IDX)))
#define GET_FILTER_FREQ(CONTROLLER, BASE, CONTROL_IDX)                         \
    (CONTROLLER)->get_param(FILTER_FREQ(BASE, CONTROL_IDX))
#define GET_FILTER_GAIN(CONTROLLER, BASE, CONTROL_IDX)                         \
    (CONTROLLER)->get_param(FILTER_GAIN(BASE, CONTROL_IDX))

using namespace bbxplug::gui::widgets;

static void draw_dashed_h_line(ImDrawList *draw_list, float start_x,
                               float end_x, float y, float segment_width,
                               float spacing, ImU32 col) {
    if (end_x < start_x) {
        float temp = start_x;
        start_x = end_x;
        end_x = temp;
    }

    // int segmentCount = (int)ceilf((end_x - start_x) / (segment_width +
    // spacing)); float x = start_x; for (int i = 0; i < segmentCount; i++) {
    for (float x = start_x; x <= end_x; x += segment_width + spacing) {
        float segmentEndX = x + segment_width;
        if (segmentEndX > end_x) segmentEndX = end_x;

        draw_list->AddLine(ImVec2(x, y), ImVec2(segmentEndX, y), col);
        // x += segment_width + spacing;
    }
}

void filter_widget::draw(controller *ctrl, filter_group_id filter_group,
                         const char *id, ImVec2 size) {
    ImDrawList *draw_list = ImGui::GetWindowDrawList();
    ImVec2 ui_origin = ImGui::GetCursorScreenPos();
    ImVec2 ui_end = ImVec2(ui_origin.x + size.x, ui_origin.y + size.y);
    ImGuiID widget_id = ImGui::GetID(id);
    ImGui::InvisibleButton(id, size,
                           ImGuiButtonFlags_MouseButtonLeft |
                               ImGuiButtonFlags_MouseButtonRight);

    ImU32 graph_color = ImGui::GetColorU32(ImGuiCol_Header);

    int base_enum = get_param_base(filter_group);

    // calculate pole screen positions
    ImVec2 pole_positions[BBXS_FILTER_GROUP_COUNT];

    for (int i = 0; i < BBXS_FILTER_GROUP_COUNT; i++) {
        int filt_type = GET_FILTER_TYPE(ctrl, base_enum, i);
        if (filt_type != BBXS_FILTER_TYPE_OFF) {
            float freq_n =
                GET_FILTER_FREQ(ctrl, base_enum, i) / BBXS_FILTER_FREQ_MAX;
            float gain_n =
                GET_FILTER_GAIN(ctrl, base_enum, i) / BBXS_FILTER_GAIN_MAX;

            float draw_x =
                floor((ui_end.x - ui_origin.x) * freq_n + ui_origin.x);
            float draw_y = floor((ui_origin.y - ui_end.y) * gain_n + ui_end.y);

            pole_positions[i] = ImVec2(draw_x, draw_y);
        }
    }

    // hover/insertion state
    int hovered_pole_index = -1;
    bbxs_filter_type_e pole_insertion_type = BBXS_FILTER_TYPE_OFF;
    int pole_insertion_freq = 0;
    int pole_insertion_gain = 0;

    if (ImGui::IsItemHovered()) {
        ImVec2 mpos = ImGui::GetMousePos();

        // find the pole that is currently being hovered over
        constexpr float max_dist = 16.0;
        float hovered_pole_dist_sq = max_dist * max_dist;
        for (int i = 0; i < BBXS_FILTER_GROUP_COUNT; i++) {
            int filt_type = GET_FILTER_TYPE(ctrl, base_enum, i);
            if (filt_type != BBXS_FILTER_TYPE_OFF) {
                ImVec2 draw_pos = pole_positions[i];
                float dx = draw_pos.x - mpos.x;
                float dy = draw_pos.y - mpos.y;
                float dist_sq = dx * dx + dy * dy;

                if (dist_sq < hovered_pole_dist_sq) {
                    hovered_pole_index = i;
                    hovered_pole_dist_sq = dist_sq;
                }
            }
        }

        // if there is no currently hovered-over pole, show the insertion ui
        if (hovered_pole_index == -1) {
            float ratio_x = (mpos.x - ui_origin.x) / (ui_end.x - ui_origin.x);
            float new_freq = ratio_x * BBXS_FILTER_FREQ_MAX;
            float new_gain = (mpos.y - ui_end.y) / (ui_origin.y - ui_end.y) *
                             BBXS_FILTER_GAIN_MAX;

            if (ratio_x < 0.2f) {
                pole_insertion_type = BBXS_FILTER_TYPE_HP;
            } else if (ratio_x < 0.8f) {
                pole_insertion_type = BBXS_FILTER_TYPE_NOTCH;
            } else {
                pole_insertion_type = BBXS_FILTER_TYPE_LP;
            }

            pole_insertion_freq = new_freq;
            pole_insertion_gain = new_gain;
        }
    }

    // begin dragging
    if (ImGui::IsItemActivated()) {
        force_drag_begin = false;
        this->widget_id = widget_id;

        if (hovered_pole_index != -1) {
            active_pole_index = hovered_pole_index;
            was_dragging = false;
            pole_is_newly_added = false;

        } else if (pole_insertion_type != BBXS_FILTER_TYPE_OFF &&
                   ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            // left-click to insert pole, and then begin drag of this new pole
            for (int new_index = 0; new_index < BBXS_FILTER_GROUP_COUNT;
                 new_index++) {
                if (GET_FILTER_TYPE(ctrl, base_enum, new_index) ==
                    BBXS_FILTER_TYPE_OFF) {
                    try_begin_gesture(ctrl, FILTER_TYPE(base_enum, new_index));
                    try_begin_gesture(ctrl, FILTER_FREQ(base_enum, new_index));
                    try_begin_gesture(ctrl, FILTER_GAIN(base_enum, new_index));

                    ctrl->param_change(FILTER_TYPE(base_enum, new_index),
                                       (double)pole_insertion_type);
                    ctrl->param_change(FILTER_FREQ(base_enum, new_index),
                                       pole_insertion_freq);
                    ctrl->param_change(FILTER_GAIN(base_enum, new_index),
                                       pole_insertion_gain);

                    active_pole_index = new_index;
                    force_drag_begin = true;
                    pole_is_newly_added = true;

                    float freq_n =
                        ctrl->get_param(FILTER_FREQ(base_enum, new_index)) /
                        BBXS_FILTER_FREQ_MAX;
                    float gain_n =
                        ctrl->get_param(FILTER_GAIN(base_enum, new_index)) /
                        BBXS_FILTER_GAIN_MAX;

                    float draw_x =
                        floor((ui_end.x - ui_origin.x) * freq_n + ui_origin.x);
                    float draw_y =
                        floor((ui_origin.y - ui_end.y) * gain_n + ui_end.y);

                    pole_positions[new_index] = ImVec2(draw_x, draw_y);
                    break;
                }
            }
        }

        if (active_pole_index != -1) {
            initial_drag_pos = pole_positions[active_pole_index];
            dragging_pole_exists = true;
            has_pole_been_removed = false;
            pole_insertion_type = BBXS_FILTER_TYPE_OFF;
        }
    }

    int type_param_idx = FILTER_TYPE(base_enum, active_pole_index);
    int freq_param_idx = FILTER_FREQ(base_enum, active_pole_index);
    int gain_param_idx = FILTER_GAIN(base_enum, active_pole_index);

    if (ImGui::IsItemDeactivated() && active_pole_index != -1) {
        if (was_dragging) {
            if (dragging_pole_exists) {
                try_end_gesture(ctrl, freq_param_idx);
                try_end_gesture(ctrl, gain_param_idx);
            }

            // if the pole was ever removed while dragging, end the
            // consequent gestures
            if (has_pole_been_removed) {
                try_end_gesture(ctrl, type_param_idx);
                for (int i = active_pole_index + 1; i < BBXS_FILTER_GROUP_COUNT;
                     i++) {
                    try_end_gesture(ctrl, FILTER_TYPE(base_enum, i));
                    try_end_gesture(ctrl, FILTER_FREQ(base_enum, i));
                    try_end_gesture(ctrl, FILTER_GAIN(base_enum, i));
                }
            } else if (pole_is_newly_added) {
                try_end_gesture(ctrl, type_param_idx);
            }
        } else {
            // a left click will remove the pole
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                for (int i = active_pole_index; i < BBXS_FILTER_GROUP_COUNT;
                     i++) {
                    try_begin_gesture(ctrl, FILTER_TYPE(base_enum, i));
                    try_begin_gesture(ctrl, FILTER_FREQ(base_enum, i));
                    try_begin_gesture(ctrl, FILTER_GAIN(base_enum, i));
                }

                remove_pole(ctrl, filter_group, active_pole_index);
            }

            // a right click will remove the pole without shifting the list
            else if (ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
                try_begin_gesture(ctrl, type_param_idx);
                try_begin_gesture(ctrl, freq_param_idx);
                try_begin_gesture(ctrl, gain_param_idx);

                ctrl->param_change(type_param_idx,
                                   (double)BBXS_FILTER_TYPE_OFF);
                ctrl->param_change(freq_param_idx, 0.0);
                ctrl->param_change(gain_param_idx, BBXS_FILTER_GAIN_CENTER);

                try_end_gesture(ctrl, type_param_idx);
                try_end_gesture(ctrl, freq_param_idx);
                try_end_gesture(ctrl, gain_param_idx);
            }
        }

        for (uint32_t param_idx : active_gestures) {
            ctrl->param_gesture_end(param_idx);
        }
        active_gestures.clear();

        active_pole_index = -1;
    }

    if (ImGui::IsItemActive() && active_pole_index != -1) {
        hovered_pole_index = active_pole_index;

        if (ImGui::IsMouseDragging(ImGuiMouseButton_Left) || force_drag_begin) {
            if (!was_dragging) {
                try_begin_gesture(ctrl, freq_param_idx);
                try_begin_gesture(ctrl, gain_param_idx);

                dragging_pole_type =
                    (bbxs_filter_type_e)ctrl->get_param(type_param_idx);
            }

            was_dragging = true;
            ImVec2 delta = ImGui::GetMouseDragDelta();
            ImVec2 new_pos;
            new_pos.x = initial_drag_pos.x + delta.x;
            new_pos.y = initial_drag_pos.y + delta.y;

            float new_freq = (new_pos.x - ui_origin.x) /
                             (ui_end.x - ui_origin.x) * BBXS_FILTER_FREQ_MAX;
            float new_gain = (new_pos.y - ui_end.y) / (ui_origin.y - ui_end.y) *
                             BBXS_FILTER_GAIN_MAX;

            new_freq = floorf(new_freq + 0.5);
            new_gain = floorf(
                util::clamp(new_gain, 0.f, (float)BBXS_FILTER_GAIN_MAX) + 0.5);

            // prevent x overlap between poles
            for (int i = 0; i < BBXS_FILTER_GROUP_COUNT; i++) {
                int type = GET_FILTER_TYPE(ctrl, base_enum, i);
                if (type == BBXS_FILTER_TYPE_OFF) continue;

                double o_freq = GET_FILTER_FREQ(ctrl, base_enum, i);
                if (new_freq == o_freq) {
                    new_freq = ctrl->get_param(
                        FILTER_FREQ(base_enum, active_pole_index));
                    break;
                }
            }

            // pole disappears when out of freq bounds
            bool pole_exists =
                new_freq >= 0.0 && new_freq <= BBXS_FILTER_FREQ_MAX;
            if (dragging_pole_exists != pole_exists) {
                dragging_pole_exists = pole_exists;

                if (!pole_exists) {
                    if (!has_pole_been_removed) {
                        try_begin_gesture(ctrl, type_param_idx);
                        for (int i = active_pole_index + 1;
                             i < BBXS_FILTER_GROUP_COUNT; i++) {
                            try_begin_gesture(ctrl, FILTER_TYPE(base_enum, i));
                            try_begin_gesture(ctrl, FILTER_FREQ(base_enum, i));
                            try_begin_gesture(ctrl, FILTER_GAIN(base_enum, i));
                        }
                    }
                    has_pole_been_removed = true;

                    remove_pole(ctrl, filter_group, active_pole_index);
                } else {
                    insert_pole(ctrl, filter_group, active_pole_index,
                                dragging_pole_type, new_freq, new_gain);
                }
            }

            new_pos.x = floor((ui_end.x - ui_origin.x) *
                                  (new_freq / BBXS_FILTER_FREQ_MAX) +
                              ui_origin.x);
            new_pos.y = floor((ui_origin.y - ui_end.y) *
                                  (new_gain / BBXS_FILTER_GAIN_MAX) +
                              ui_end.y);

            if (pole_exists) {
                ctrl->param_change(freq_param_idx, new_freq);
                ctrl->param_change(gain_param_idx, new_gain);
                pole_positions[active_pole_index] = new_pos;
            } else {
                hovered_pole_index = -1;
            }
        }
    }

    // now, do the drawing
    // draw frequency response graph
    constexpr double ref_sample_rate = 48000;
    float last_y;
    float last_x;
    for (int i = 0; i < BBXS_FILTER_FREQ_RANGE * 2; i++) {
        double freq_index = (double)i / 2.0;
        double hz = bbxs_freq_setting_to_hz(freq_index);

        double linear_gain = 1.0;
        for (int ctl = 0; ctl < BBXS_FILTER_GROUP_COUNT; ctl++) {
            bbxs_complex_s cmp;
            bbxs_analyze_freq_response(GET_FILTER_TYPE(ctrl, base_enum, ctl),
                                       GET_FILTER_FREQ(ctrl, base_enum, ctl),
                                       GET_FILTER_GAIN(ctrl, base_enum, ctl),
                                       hz, ref_sample_rate, &cmp);

            linear_gain *= sqrt(cmp.real * cmp.real + cmp.imag * cmp.imag);
        }

        double gain_setting = bbxs_linear_gain_to_setting(linear_gain);
        float gain_y_normalized = (gain_setting / BBXS_FILTER_GAIN_MAX);
        if (gain_y_normalized < 0.0) gain_y_normalized = 0.0;
        if (gain_y_normalized > 1.0) gain_y_normalized = 1.0;

        float y = (ui_origin.y - ui_end.y) * gain_y_normalized + ui_end.y;
        float x = floor((ui_end.x - ui_origin.x) *
                            ((float)freq_index / BBXS_FILTER_FREQ_MAX) +
                        ui_origin.x);

        if (i > 0 &&
            (fabs(y - ui_end.y) >= 2 || fabs(last_y - ui_end.y) >= 2)) {
            draw_list->AddQuadFilled(ImVec2(x, y), ImVec2(x, ui_end.y),
                                     ImVec2(last_x, ui_end.y),
                                     ImVec2(last_x, last_y), graph_color);
        }

        last_x = x;
        last_y = y;
    }

    // draw the poles
    ImU32 pole_color = ImGui::GetColorU32(ImGuiCol_HeaderActive);
    ImU32 pole_active_color = ImGui::GetColorU32(ImGuiCol_Text);
    for (int i = 0; i < BBXS_FILTER_GROUP_COUNT; i++) {
        auto filt_type = GET_FILTER_TYPE(ctrl, base_enum, i);
        if (filt_type != BBXS_FILTER_TYPE_OFF) {
            ImU32 color =
                i == hovered_pole_index ? pole_active_color : pole_color;

            ImVec2 draw_pos = pole_positions[i];
            float draw_x = draw_pos.x;
            float draw_y = draw_pos.y;

            // draw lp/hp dashed lines
            switch (filt_type) {
            case BBXS_FILTER_TYPE_LP:
                draw_dashed_h_line(draw_list, draw_x, ui_end.x, draw_y, 3.0,
                                   2.0, pole_color);
                break;

            case BBXS_FILTER_TYPE_HP:
                draw_dashed_h_line(draw_list, ui_origin.x, draw_x, draw_y, 3.0,
                                   2.0, pole_color);
                break;

            default:
                break;
            }

            // draw circle
            float radius =
                widget_id == this->widget_id && active_pole_index == i ? 3.5
                                                                       : 2.5;
            draw_list->AddCircleFilled(ImVec2(draw_x, draw_y), radius, color);
        }
    }

    // draw hovered/active pole info
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
        char text_buf[64];
        const char *pole_type_str;
        bool insertion = pole_insertion_type != BBXS_FILTER_TYPE_OFF;

        bbxs_filter_type_e pole_type;
        if (insertion)
            pole_type = pole_insertion_type;
        else
            pole_type = GET_FILTER_TYPE(ctrl, base_enum, hovered_pole_index);
        switch (pole_type) {
        case BBXS_FILTER_TYPE_HP:
            pole_type_str = "high-pass";
            break;

        case BBXS_FILTER_TYPE_LP:
            pole_type_str = "low-pass";
            break;

        case BBXS_FILTER_TYPE_NOTCH:
            pole_type_str = "peak";
            break;

        default:
            pole_type_str = nullptr;
            break;
        }

        if (pole_type_str) {
            if (insertion) {
                snprintf(text_buf, 64, "+ %s", pole_type_str);
            } else {
                snprintf(text_buf, 64, "%i: %s", hovered_pole_index + 1,
                         pole_type_str);
            }

            draw_list->AddText(
                ImVec2(ui_origin.x, ui_end.y - ImGui::GetFontSize()),
                pole_color, text_buf);
        }
    }
}

void filter_widget::try_begin_gesture(controller *ctrl, uint32_t param_idx) {
    auto it =
        std::find(active_gestures.begin(), active_gestures.end(), param_idx);
    if (it == active_gestures.end()) {
        active_gestures.push_back(param_idx);
        ctrl->param_gesture_begin(param_idx);
    }
}

void filter_widget::try_end_gesture(controller *ctrl, uint32_t param_idx) {
    auto it =
        std::find(active_gestures.begin(), active_gestures.end(), param_idx);
    if (it != active_gestures.end()) {
        active_gestures.erase(it);
        ctrl->param_gesture_end(param_idx);
    }
}

void filter_widget::remove_pole(controller *ctrl, filter_group_id group,
                                int control_idx) {
    assert(control_idx >= 0 && control_idx < BBXS_FILTER_GROUP_COUNT);

    int base_enum = get_param_base(group);

    constexpr int last_idx = BBXS_FILTER_GROUP_COUNT - 1;
    for (int i = control_idx; i < last_idx; i++) {
        ctrl->param_change(base_enum + i * 3,
                           ctrl->get_param(base_enum + (i + 1) * 3));
        ctrl->param_change(base_enum + i * 3 + 1,
                           ctrl->get_param(base_enum + (i + 1) * 3 + 1));
        ctrl->param_change(base_enum + i * 3 + 2,
                           ctrl->get_param(base_enum + (i + 1) * 3 + 2));
    }

    ctrl->param_change(base_enum + last_idx * 3, (double)BBXS_FILTER_TYPE_OFF);
    ctrl->param_change(base_enum + last_idx * 3 + 1, 0.0);
    ctrl->param_change(base_enum + last_idx * 3 + 2, BBXS_FILTER_GAIN_CENTER);
}

int filter_widget::get_param_base(filter_group_id group) {
    int base_enum = 0;
    switch (group) {
    case FILTER_GROUP_EQ:
        base_enum = BBXPLUG_FXPARAM(EQ, TYPE0);
        break;

    case FILTER_GROUP_NOTE:
        base_enum = BBXPLUG_GSYNPARAM(NOTE_FILTER_TYPE0);
        break;
    }
    return base_enum;
}

void filter_widget::insert_pole(controller *ctrl, filter_group_id group,
                                int control_idx, bbxs_filter_type_e type,
                                double freq, double gain) {
    assert(control_idx >= 0 && control_idx < BBXS_FILTER_GROUP_COUNT);

    int base_enum = get_param_base(group);

    for (int i = BBXS_FILTER_GROUP_COUNT - 2; i >= control_idx; i--) {
        ctrl->param_change(base_enum + (i + 1) * 3,
                           ctrl->get_param(base_enum + i * 3));
        ctrl->param_change(base_enum + (i + 1) * 3 + 1,
                           ctrl->get_param(base_enum + i * 3 + 1));
        ctrl->param_change(base_enum + (i + 1) * 3 + 2,
                           ctrl->get_param(base_enum + i * 3 + 2));
    }

    ctrl->param_change(base_enum + control_idx * 3, type);
    ctrl->param_change(base_enum + control_idx * 3 + 1, freq);
    ctrl->param_change(base_enum + control_idx * 3 + 2, gain);
}