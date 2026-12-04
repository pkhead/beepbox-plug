#pragma once

#include <beepbox_synth.h>
#include <imgui/imgui.h>
#include <vector>

#include "../controller.hpp"

namespace bbxplug::gui::widgets {

enum filter_group_id { FILTER_GROUP_EQ, FILTER_GROUP_NOTE };

class fade_editor {
public:
  void draw(const char *id, controller *ctrl, ImVec2 size);

private:
  int fade_drag_mode{};
  double fade_drag_init{};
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

}