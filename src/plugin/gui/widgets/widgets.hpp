#pragma once

#include <beepbox_synth.h>
#include <cstddef>
#include <cstdint>
#include <imgui/imgui.h>
#include <vector>

#include "../controller.hpp"

namespace bbxplug::gui::widgets {

enum filter_group_id { FILTER_GROUP_EQ, FILTER_GROUP_NOTE };

// returns true if wave was changed
bool draw_wave_editor(const char *id, int8_t *wave, size_t wave_length,
                      float ui_width, float ui_height_scale = 1.0);

class fade_editor {
  public:
    void draw(const char *id, controller *ctrl, ImVec2 size);

  private:
    int fade_drag_mode{};
    double fade_drag_init{};
};

class harmonics_editor {
  public:
    void draw(const char *id, controller *ctrl, param_id param_base,
              ImVec2 size);

  private:
    bool active_gestures[BBXS_HARMONICS_CONTROL_COUNT]{};
};

class spectrum_editor {
  public:
    void draw(const char *id, controller *ctrl, param_id param_base,
              ImVec2 size);

  private:
    bool active_gestures[BBXS_SPECTRUM_CONTROL_COUNT]{};
};

class filter_editor {
  public:
    void draw(const char *id, controller *ctrl, filter_group_id group,
              ImVec2 size);

  private:
    void insert_pole(controller *ctrl, filter_group_id group, int control_idx,
                     bbxs_filter_type_e type, double freq, double gain);
    void remove_pole(controller *ctrl, filter_group_id group, int control_idx);
    int get_param_base(filter_group_id group);
    void try_begin_gesture(controller *ctrl, uint32_t param_idx);
    void try_end_gesture(controller *ctrl, uint32_t param_idx);

    ImGuiID widget_id{};

    int active_pole_index{};
    bool was_dragging = false;
    ImVec2 initial_drag_pos{};
    std::vector<int> active_gestures{};

    bbxs_filter_type_e dragging_pole_type{};
    bool dragging_pole_exists{};
    bool has_pole_been_removed = false; // if the pole was ever removed during
                                        // the drag
    bool pole_is_newly_added = false;
    bool force_drag_begin = false;
};

} // namespace bbxplug::gui::widgets