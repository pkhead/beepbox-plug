#pragma once
#include <plugwin/window.hpp>
#include <unordered_map>
#include <cmath>

#include "../params.hpp"
#include "../util.hpp"
#include "../log_source.hpp"

namespace bbxplug::gui {

class interface; // forward declaration. see "interface.hpp"

class controller : public log_source {
  public:
    controller(gui::interface *interface);

    void event(plugwin::window_event ev);
    void draw();
    void sync();

    bool use_custom_color = false;
    util::color custom_color;

  protected:
    gui::interface *const interface;

    bbxs_synth_type_e synth_type = (bbxs_synth_type_e)-1;
    std::unordered_map<param_id, double> params;

    struct {
      bool show_pan_delay = false;
    } instr_page = {};

    inline double get_param(param_id id) {
      const auto &it = params.find(id);
      if (it == params.end()) return NAN;
      return it->second;
    }

    void param_gesture_begin(param_id id);
    void param_change(param_id id, double new_value);
    void param_gesture_end(param_id id);
    void param_item_controls(param_id id);

    double slider_parameter(bbxplug::param_id param_id, const char *id,
                            float v_min, float v_max, const char *fmt = "%.3f",
                            bool normalized = false);

    void init_imgui();

    void draw_tab_instrument();
    void draw_tab_presets();
    void draw_tab_control();
    void draw_tab_preferences();
};

} // namespace bbxplug::gui