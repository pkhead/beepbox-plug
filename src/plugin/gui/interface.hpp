#pragma once
#include "../log_source.hpp"
#include "../util.hpp"
#include "controller.hpp"
#include "widgets/widgets.hpp"

namespace bbxplug::gui {

// forward declaration of window defined in window.hpp
class window;

class interface : public log_source {
  public:
    interface(gui::controller *controller, gui::window *window);

    bool use_custom_color = false;
    util::color custom_color;

    virtual void event(plugwin::window_event ev);
    virtual void draw();

  protected:
    gui::controller *control;
    gui::window *const window;

    void param_item_controls(param_id id);

    bool slider_parameter(bbxplug::param_id param_id, const char *id,
                          float v_min, float v_max, const char *fmt = "%.3f",
                          bool normalized = false);
    bool islider_parameter(bbxplug::param_id param_id, const char *id,
                           int v_min, int v_max, const char *fmt = "%i",
                           bool normalized = false);
    bool vert_slider_parameter(bbxplug::param_id param_id, const char *id,
                               ImVec2 size, float v_min, float v_max,
                               const char *fmt = "%.3f",
                               bool normalized = false);

    bool checkbox_parameter(bbxplug::param_id param_id, const char *id,
                            bool *new_value);

    template <typename... Args>
    bool combo_parameter(bbxplug::param_id param_id, const char *id,
                         int *new_item, Args... args) {
        bool changed = false;
        int v = (int)control->get_param(param_id);
        if (ImGui::Combo(id, &v, args...)) {
            changed = true;
            control->param_gesture_begin(param_id);
            control->param_change(param_id, (double)v);
            control->param_gesture_end(param_id);
        }
        param_item_controls(param_id);
        if (new_item) *new_item = v;
        return changed;
    }

    void init_imgui();

    void draw_tab_presets();
    void draw_tab_control();
    void draw_tab_preferences();

    void draw_filter_page(widgets::filter_editor *editor,
                          widgets::filter_group_id group);
    void draw_audio_effect_parameters();
};

} // namespace bbxplug::gui