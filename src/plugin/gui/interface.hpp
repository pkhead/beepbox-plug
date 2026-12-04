#pragma once
#include "../log_source.hpp"
#include "../util.hpp"
#include "controller.hpp"

namespace bbxplug::gui {

class interface : public log_source {
  public:
    interface(gui::controller *controller);

    bool use_custom_color = false;
    util::color custom_color;

    void event(plugwin::window_event ev);
    void draw();

  protected:
    gui::controller *control;

    struct {
        bool show_pan_delay = false;
    } instr_page = {};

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