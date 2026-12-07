#include <beepbox_synth.h>
#include <imgui/imgui.h>

#include "../params.hpp"
#include "imguix.hpp"
#include "instr_interface.hpp"
#include "param_macros.hpp"

using namespace bbxplug::gui;

constexpr size_t CHIP_WAVE_LENGTH = 64;

void instr_interface::draw_chip_gui1() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Wave");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);

    const bbxs_param_info_s *p_info = bbxs_synth_param_info(
        control->get_synth_type(), BBXS_CHIP_PARAM_WAVEFORM);
    assert(p_info);
    const char **wave_names = p_info->enum_values;
    combo_parameter(SPARAM(CHIP, WAVEFORM), "##wave", nullptr, wave_names,
                    BBXS_CHIP_WAVE_COUNT);
}

void instr_interface::draw_chip_gui2() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Unison");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);

    const bbxs_param_info_s *p_info =
        bbxs_synth_param_info(BBXS_SYNTH_CHIP, BBXS_CHIP_PARAM_UNISON);
    assert(p_info);
    const char **unison_names = p_info->enum_values;
    combo_parameter(SPARAM(CHIP, UNISON), "##unison", nullptr, unison_names,
                    BBXS_UNISON_COUNT);
}

void instr_interface::draw_fm_gui() {
    // operator parameters
    static const char *name[] = {"1.", "2.", "3.", "4."};

    // algorithm
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Algorithm");

    imguix::same_line_right_col();
    float algo_end_x = ImGui::GetCursorPosX();
    ImGui::SetNextItemWidth(-FLT_MIN);

    const bbxs_param_info_s *p_algo_info =
        bbxs_synth_param_info(BBXS_SYNTH_FM, BBXS_FM_PARAM_ALGORITHM);
    assert(p_algo_info);
    const char **algo_names = p_algo_info->enum_values;
    combo_parameter(SPARAM(FM, ALGORITHM), "##algo", nullptr, algo_names,
                    p_algo_info->max_value);

    // operator parameters
    for (int op = 0; op < 4; op++) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s", name[op]);
        ImGui::PushID(op);

        ImGui::SameLine();
        ImGui::SetNextItemWidth(algo_end_x - ImGui::GetCursorPosX() -
                                ImGui::GetStyle().ItemSpacing.x);

        param_id freq_pid = SPARAM(FM, FREQ1) + op * 2;
        int freq_pid_local = freq_pid & PARAM_LOCAL_INDEX_MASK;

        const bbxs_param_info_s *p_info =
            bbxs_synth_param_info(BBXS_SYNTH_FM, freq_pid_local);
        assert(p_info);
        const char **freq_ratios = p_info->enum_values;
        combo_parameter(freq_pid, "##freq", nullptr, freq_ratios,
                        BBXS_FM_FREQ_COUNT, ImGuiComboFlags_HeightLargest);

        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        islider_parameter(SPARAM(FM, VOLUME1) + op * 2, "##vol", 0, 15);
        ImGui::PopID();
    }

    // feedback type
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Feedback");

    imguix::same_line_right_col();
    float feedback_end_x = ImGui::GetCursorPosX();
    ImGui::SetNextItemWidth(-FLT_MIN);

    const bbxs_param_info_s *p_fdbk_info =
        bbxs_synth_param_info(BBXS_SYNTH_FM, BBXS_FM_PARAM_FEEDBACK_TYPE);
    assert(p_fdbk_info);
    const char **feedback_names = p_fdbk_info->enum_values;
    combo_parameter(SPARAM(FM, FEEDBACK_TYPE), "##fdbk", nullptr,
                    feedback_names, BBXS_FM_FEEDBACK_TYPE_COUNT);

    // feedback volume
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Fdback Vol");

    imguix::same_line_right_col();
    ImGui::SetCursorPosX(feedback_end_x);
    ImGui::SetNextItemWidth(-FLT_MIN);
    islider_parameter(SPARAM(FM, FEEDBACK_VOLUME), "##vol", 0, 15);
}

void instr_interface::draw_noise_gui1() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Noise");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);

    const bbxs_param_info_s *p_info =
        bbxs_synth_param_info(BBXS_SYNTH_NOISE, BBXS_NOISE_PARAM_TYPE);
    assert(p_info);
    const char **noise_names = p_info->enum_values;
    combo_parameter(SPARAM(NOISE, TYPE), "##wave", nullptr, noise_names,
                    BBXS_NOISE_COUNT);
}

void instr_interface::draw_noise_gui2() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Unison");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);

    const bbxs_param_info_s *p_info =
        bbxs_synth_param_info(BBXS_SYNTH_NOISE, BBXS_NOISE_PARAM_UNISON);
    assert(p_info);
    const char **unison_names = p_info->enum_values;
    combo_parameter(SPARAM(NOISE, UNISON), "##unison", nullptr, unison_names,
                    BBXS_UNISON_COUNT);
}

void instr_interface::draw_pwm_gui() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Pulse Width");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    islider_parameter(SPARAM(PULSE_WIDTH, WIDTH), "##pwm", BBXS_PULSE_WIDTH_MIN,
                      BBXS_PULSE_WIDTH_MAX);
}

void instr_interface::draw_supersaw_gui() {
    ImGui::PushItemWidth(-FLT_MIN);

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Dynamism");
    imguix::same_line_right_col();
    islider_parameter(SPARAM(SUPERSAW, DYNAMISM), "##dyn", 0,
                      BBXS_SUPERSAW_DYNAMISM_MAX);

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Spread");
    imguix::same_line_right_col();
    islider_parameter(SPARAM(SUPERSAW, SPREAD), "##spread", 0,
                      BBXS_SUPERSAW_SPREAD_MAX);

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Saw↔Pulse");
    imguix::same_line_right_col();
    islider_parameter(SPARAM(SUPERSAW, SHAPE), "##shape", 0,
                      BBXS_SUPERSAW_SHAPE_MAX);

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Pulse Width");
    imguix::same_line_right_col();
    islider_parameter(SPARAM(SUPERSAW, PULSE_WIDTH), "##width", 0,
                      BBXS_PULSE_WIDTH_MAX);

    ImGui::PopItemWidth();
}

void instr_interface::draw_harmonics_gui() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Harmonics");

    imguix::same_line_right_col();
    instr_tab.harmonics_editor.draw("harmonicsctl", control,
                                    SPARAM(HARMONICS, CONTROL_FIRST),
                                    ImVec2(ImGui::GetContentRegionAvail().x,
                                           ImGui::GetFrameHeight() * 1.75f));

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Unison");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);

    const bbxs_param_info_s *p_info = bbxs_synth_param_info(
        BBXS_SYNTH_HARMONICS, BBXS_HARMONICS_PARAM_UNISON);
    assert(p_info);
    const char **unison_names = p_info->enum_values;
    combo_parameter(SPARAM(HARMONICS, UNISON), "##unison", nullptr,
                    unison_names, BBXS_UNISON_COUNT);
}

void instr_interface::draw_picked_string_gui() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Harmonics");

    imguix::same_line_right_col();
    instr_tab.harmonics_editor.draw("harmonicsctl", control,
                                    SPARAM(PICKED_STRING, CONTROL_FIRST),
                                    ImVec2(ImGui::GetContentRegionAvail().x,
                                           ImGui::GetFrameHeight() * 1.75f));

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Sustain");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    islider_parameter(SPARAM(PICKED_STRING, SUSTAIN), "##sus", 0,
                      BBXS_PICKED_STRING_SUSTAIN_MAX);

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Unison");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);

    const bbxs_param_info_s *p_info = bbxs_synth_param_info(
        BBXS_SYNTH_PICKED_STRING, BBXS_PICKED_STRING_PARAM_UNISON);
    assert(p_info);
    const char **unison_names = p_info->enum_values;
    combo_parameter(SPARAM(PICKED_STRING, UNISON), "##unison", nullptr,
                    unison_names, BBXS_UNISON_COUNT);
}

void instr_interface::draw_spectrum_gui() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Spectrum");

    imguix::same_line_right_col();
    instr_tab.spectrum_editor.draw("##spectrum", control,
                                   SPARAM(SPECTRUM, CONTROL_FIRST),
                                   ImVec2(ImGui::GetContentRegionAvail().x,
                                          ImGui::GetFrameHeight() * 1.75f));
}

void instr_interface::draw_custom_chip_gui1() {
    ImGui::AlignTextToFramePadding();

    size_t exstate_sz;
    int8_t *chip_wave = (int8_t *)control->get_exstate(&exstate_sz);
    assert(exstate_sz == sizeof(int8_t[CHIP_WAVE_LENGTH]));
    if (exstate_sz != sizeof(int8_t[CHIP_WAVE_LENGTH])) {
        BBXPLUG_LOG_ERROR(
            "instr_interface::draw_custom_chip_gui1: invalid exstate size");
    }

    float pad_x = ImGui::CalcTextSize("MMMM").x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + pad_x);

    float wave_width = ImGui::GetContentRegionAvail().x - pad_x;
    bool is_dirty = widgets::draw_wave_editor("##wave", chip_wave,
                                              CHIP_WAVE_LENGTH, wave_width);

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + pad_x);
    float center_x = ImGui::GetCursorPosX() + wave_width / 2.f;

    ImGuiStyle &style = ImGui::GetStyle();

    const char *load_preset_txt = "Load Preset";

    float content_width =
        ImGui::CalcTextSize(load_preset_txt).x + style.FramePadding.x * 2;
    // + style.ItemSpacing.x + ImGui::CalcTextSize("+").x
    // + style.FramePadding.x * 2;

    ImGui::SetCursorPosX(center_x - content_width / 2.f);

    ImVec2 load_preset_btn_pos = ImGui::GetCursorScreenPos();
    if (ImGui::SmallButton(load_preset_txt)) {
        ImGui::OpenPopup("CustomChipPopup");
    }
    // ImGui::SameLine();
    // if (ImGui::SmallButton("+")) {
    //     currentPage = PAGE_CUSTOM_CHIP;
    // }

    ImGui::SetNextWindowPos(
        ImVec2(load_preset_btn_pos.x,
               load_preset_btn_pos.y + ImGui::GetFontSize()),
        ImGuiCond_Appearing);
    if (ImGui::BeginPopup("CustomChipPopup")) {
        const char *const *waveform_names = bbxs_get_chip_waveform_names();

        const char *name;
        for (int i = 0; (name = waveform_names[i]); ++i) {
            ImGui::PushID(i);
            if (ImGui::Selectable(name)) {
                apply_custom_chip_preset(i, chip_wave);
                is_dirty = true;
            }
            ImGui::PopID();
        }

        ImGui::EndPopup();
    }

    if (is_dirty) control->invalidate_exstate();
}

void instr_interface::draw_custom_chip_gui2() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Unison");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);

    const bbxs_param_info_s *p_info = bbxs_synth_param_info(
        BBXS_SYNTH_CUSTOM_CHIP, BBXS_CUSTOM_CHIP_PARAM_UNISON);
    assert(p_info);
    const char **unison_names = p_info->enum_values;
    combo_parameter(SPARAM(CUSTOM_CHIP, UNISON), "##unison", nullptr,
                    unison_names, BBXS_UNISON_COUNT);
}