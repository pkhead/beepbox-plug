#pragma once
#include "../log_source.hpp"
#include "../util.hpp"
#include "controller.hpp"
#include "interface.hpp"
#include "widgets/widgets.hpp"

namespace bbxplug::gui {

class instr_interface : public interface {
  public:
    instr_interface(gui::controller *controller, gui::window *window);

    void draw() override;

  private:
    enum instr_page { INSTR_PAGE_MAIN, INSTR_PAGE_EQ, INSTR_PAGE_NOTE_FILTER };
    enum filter_group_id { FILTER_GROUP_EQ, FILTER_GROUP_NOTE };

    struct {
        instr_page cur_page;

        widgets::filter_editor filter_editor;
        widgets::fade_editor fade_editor;
        widgets::harmonics_editor harmonics_editor;
        widgets::spectrum_editor spectrum_editor;

        bool show_pan_delay = false;
    } instr_tab = {};

    void draw_tab_instrument();

    // synth type editors
    void draw_fm_gui();
    void draw_chip_gui1();
    void draw_chip_gui2();
    void draw_custom_chip_gui1();
    void draw_custom_chip_gui2();
    void draw_harmonics_gui();
    void draw_spectrum_gui();
    void draw_noise_gui1();
    void draw_noise_gui2();
    void draw_pwm_gui();
    void draw_picked_string_gui();
    void draw_supersaw_gui();

    void draw_envelope_editor();
    void draw_effect_editor();
    void draw_modulation_pad();
    void draw_eq_page(filter_group_id group);

    // synth editor widgets
    void draw_fade_editor(const char *id, ImVec2 size);
    void draw_harmonics_editor(const char *id, param_id pid, ImVec2 size);
    void draw_spectrum_editor(const char *id, param_id base_pid, ImVec2 size);
    void draw_wave_editor(const char *id, int8_t *wave, int wave_length,
                          float ui_width, float ui_height_scale = 1.f);
};

} // namespace bbxplug::gui