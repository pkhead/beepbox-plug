#include "instr_interface.hpp"

#include <beepbox_synth.h>
#include <cfloat>
#include <cmath>
#include <imgui/imgui.h>

#include "../params.hpp"
#include "imguix.hpp"

#define CPARAM(MODULE, NAME) BBXPLUG_CTLPARAM(MODULE, NAME)
#define PARAM(MODULE, NAME) param_global_id(bbxplug::MODULE_##MODULE, NAME)
#define SPARAM(TYPE, NAME)                                                     \
    param_global_id(bbxplug::MODULE_SYNTH, BBXS_##TYPE##_PARAM_##NAME)
#define GSPARAM(NAME) BBXPLUG_GSYNPARAM(NAME)
#define IS_EFFECT_ENABLED(NAME)                                                \
    (control->get_param(CPARAM(EFFECT, ENABLE_##NAME)) != 0)

using namespace bbxplug::gui;

constexpr size_t CHIP_WAVE_LENGTH = 64;

instr_interface::instr_interface(gui::controller *controller,
                                 gui::window *window)
    : interface(controller, window) {}

void instr_interface::draw() {
    interface::draw();

    // create this last so that, on initialization, imgui will focus this window
    if (ImGui::Begin("Instrument", nullptr, ImGuiWindowFlags_NoScrollbar))
        draw_tab_instrument();
    ImGui::End();
}

void instr_interface::draw_tab_instrument() {
    imguix::close_button("CloseTab");
    ImGui::SameLine();
    ImGui::SeparatorText("Instrument");

    // type
    static const char *types[BBXS_SYNTH_COUNT] = {
        "chip wave", "pulse width", "supersaw",    "harmonics", "picked string",
        "spectrum",  "FM",          "custom chip", "noise"};

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Type");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    int curType = control->get_param(CPARAM(SYNTH, TYPE));
    if (ImGui::Combo("##gentype", &curType, types, BBXS_SYNTH_COUNT)) {
        control->param_gesture_begin(CPARAM(SYNTH, TYPE));
        control->param_change(CPARAM(SYNTH, TYPE), (double)curType);
        control->param_gesture_end(CPARAM(SYNTH, TYPE));
    }

    // volume
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Volume");
    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    slider_parameter(PARAM(VOLUME, BBXS_VOLUME_PARAM_VOLUME), "##volume", -25.0,
                     25.0, "%.0f");

    // panning
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Panning");
    ImGui::SameLine();
    if (imguix::small_arrow_button("PanningArrowButton", ImGuiDir_Down))
        instr_tab.show_pan_delay = !instr_tab.show_pan_delay;

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    slider_parameter(PARAM(PANNING, BBXS_PANNING_PARAM_PAN), "##panning", 0.f,
                     BBXS_PAN_VALUE_MAX, "%.0f");

    // pan delay
    if (instr_tab.show_pan_delay) {
        ImGui::AlignTextToFramePadding();
        ImGui::Bullet();
        ImGui::Text("Delay");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        slider_parameter(PARAM(PANNING, BBXS_PANNING_PARAM_PAN_DELAY),
                         "##panDelay", 0.f, BBXS_PAN_DELAY_MAX, "%.0f");
    }

    // a bit annoying that some uis separated like this
    switch (control->get_synth_type()) {
    case BBXS_SYNTH_CHIP:
        draw_chip_gui1();
        break;
    case BBXS_SYNTH_CUSTOM_CHIP:
        draw_custom_chip_gui1();
        break;
    case BBXS_SYNTH_NOISE:
        draw_noise_gui1();
        break;

    default:
        break;
    }

    // eq
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                        ImGui::GetStyle().ItemInnerSpacing);
    ImGui::Text("EQ Filt");

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.f, 0.f));
    ImGui::SameLine();
    if (ImGui::SmallButton("+##eqMaximize")) {
        instr_tab.cur_page = INSTR_PAGE_EQ;
    }
    ImGui::PopStyleVar(2);

    imguix::same_line_right_col();
    instr_tab.filter_editor.draw("eqctl", control, widgets::FILTER_GROUP_EQ,
                                 ImVec2(ImGui::GetContentRegionAvail().x,
                                        ImGui::GetFrameHeight() * 1.75f));

    // fade in/out
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Fade In/Out");
    imguix::same_line_right_col();
    instr_tab.fade_editor.draw("fadectl", control,
                               ImVec2(ImGui::GetContentRegionAvail().x,
                                      ImGui::GetFrameHeight() * 1.75f));

    // specific instrument
    switch (control->get_synth_type()) {
    case BBXS_SYNTH_FM:
        draw_fm_gui();
        break;
    case BBXS_SYNTH_CHIP:
        draw_chip_gui2();
        break;
    case BBXS_SYNTH_HARMONICS:
        draw_harmonics_gui();
        break;
    case BBXS_SYNTH_SPECTRUM:
        draw_spectrum_gui();
        break;
    case BBXS_SYNTH_PULSE_WIDTH:
        draw_pwm_gui();
        break;
    case BBXS_SYNTH_NOISE:
        draw_noise_gui2();
        break;
    case BBXS_SYNTH_PICKED_STRING:
        draw_picked_string_gui();
        break;
    case BBXS_SYNTH_CUSTOM_CHIP:
        draw_custom_chip_gui2();
        break;
    case BBXS_SYNTH_SUPERSAW:
        draw_supersaw_gui();
        break;

    default:
        break;
    }

    draw_effect_editor();
    draw_envelope_editor();
    draw_modulation_pad();
}

void instr_interface::draw_envelope_editor() {
    imguix::centered_text("Envelopes");
}

void instr_interface::draw_effect_editor() {
    imguix::centered_text("Effects");

    ImGui::SameLine();
    // why do i need to subtract one pixel
    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x -
                         ImGui::GetFrameHeight() - 1);

    // if (ImGui::Button("v##ToggleEffects", ImVec2(ImGui::GetFrameHeight(),
    // ImGui::GetFrameHeight()))) {
    if (ImGui::ArrowButton("##ToggleEffects", ImGuiDir_Down)) {
        ImGui::OpenPopup("EffectsMenu");
    }

    if (ImGui::BeginPopup("EffectsMenu")) {
        static const char *effectNames[] = {"transition type", "chord type",
                                            "pitch shift",     "detune",
                                            "vibrato",         "note filter"};

        for (int i = 0; i < 6; i++) {
            param_id pid = param_global_id(
                MODULE_SYNTH,
                bbxs_synth_effect_toggle_param((bbxs_synthfx_type_e)i));
            bool is_active = control->get_param(pid) != 0.0;

            if (ImGui::Selectable(effectNames[i], is_active)) {
                control->param_gesture_begin(pid);
                control->param_change(pid, (!is_active) ? 1.0 : 0.0);
                control->param_gesture_end(pid);
                ImGui::CloseCurrentPopup();
            }
        }

#define DRAW_EFFECT_TOGGLE(NAME, EFFECT_NAME)                                  \
    active = IS_EFFECT_ENABLED(EFFECT_NAME);                                   \
    if (ImGui::Selectable((NAME), active)) {                                   \
        param_id pid = BBXPLUG_CTLPARAM(EFFECT, ENABLE_##EFFECT_NAME);         \
        control->param_gesture_begin(pid);                                     \
        control->param_change(pid, (!active) ? 1.0 : 0.0);                     \
        control->param_gesture_end(pid);                                       \
    }

        bool active;
        DRAW_EFFECT_TOGGLE("distortion", DISTORTION)
        DRAW_EFFECT_TOGGLE("bitcrusher", BITCRUSHER)
        DRAW_EFFECT_TOGGLE("chorus", CHORUS)
        DRAW_EFFECT_TOGGLE("echo", ECHO)
        DRAW_EFFECT_TOGGLE("reverb", REVERB)

#undef DRAW_EFFECT_TOGGLE

        ImGui::EndPopup();
    }

    // transition type
    if (control->get_param(GSPARAM(ENABLE_TRANSITION_TYPE)) != 0.0) {
        static const char *transition_types[] = {
            "normal", "interrupt", "continue", "slide", "slide in pattern"};

        ImGui::AlignTextToFramePadding();
        ImGui::Text("Transition");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        combo_parameter(GSPARAM(TRANSITION_TYPE), "##TransitionTypes", nullptr,
                        transition_types, 4);
    }

    // chord type
    if (control->get_param(GSPARAM(ENABLE_CHORD_TYPE)) != 0.0) {
        static const char *chord_types[] = {"simultaneous", "strum", "arpeggio",
                                            "custom interval"};

        ImGui::AlignTextToFramePadding();
        ImGui::Text("Chords");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);

        int chord_type;
        combo_parameter(GSPARAM(CHORD_TYPE), "##ChordTypes", &chord_type,
                        chord_types, 4);
        if (chord_type == BBXS_CHORD_TYPE_ARPEGGIO) {
            // arpeggio speed
            ImGui::AlignTextToFramePadding();
            ImGui::Bullet();

            ImGui::Text("Speed");
            imguix::same_line_right_col();
            ImGui::SetNextItemWidth(-FLT_MIN);

            const bbxs_param_info_s *param_info = bbxs_synth_param_info(
                control->get_synth_type(), BBXS_PARAM_ARPEGGIO_SPEED);
            param_id pid_speed = GSPARAM(ARPEGGIO_SPEED);
            islider_parameter(
                pid_speed, "##ArpeggioSpeed", 0, 50,
                param_info->enum_values[(int)control->get_param(pid_speed)]);

            // fast two-note option
            ImGui::AlignTextToFramePadding();
            ImGui::Bullet();

            ImGui::Text("Fast Two-Note");
            ImGui::SameLine();
            checkbox_parameter(GSPARAM(FAST_TWO_NOTE_ARPEGGIO), "##FastTwoNote",
                               nullptr);
        }
    }

    // pitch shift
    if (control->get_param(GSPARAM(ENABLE_PITCH_SHIFT)) != 0.0) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Pitch Shift");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);

        slider_parameter(GSPARAM(PITCH_SHIFT), "##Pitch Shift", -12.f, 12.f,
                         "%.0f");
    }

    // detune
    if (control->get_param(GSPARAM(ENABLE_DETUNE)) != 0.0) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Detune");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);

        slider_parameter(GSPARAM(DETUNE), "##Detune", -200.f, 200.f, "%.0f");
    }

    // vibrato
    if (control->get_param(GSPARAM(ENABLE_VIBRATO)) != 0.0) {
        static const char *vibrato_presets[] = {"none",  "light", "delayed",
                                                "heavy", "shaky", "custom"};

        ImGui::AlignTextToFramePadding();
        ImGui::Text("Vibrato");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);

        int vibrato_preset;
        combo_parameter(GSPARAM(VIBRATO_PRESET), "##VibratoPreset",
                        &vibrato_preset, vibrato_presets, 6);

        // show custom vibrato
        if (vibrato_preset == BBXS_VIBRATO_PRESET_CUSTOM) {
            // vibrato depth
            ImGui::AlignTextToFramePadding();
            ImGui::Bullet();
            ImGui::Text("Depth");

            imguix::same_line_right_col();
            ImGui::SetNextItemWidth(-FLT_MIN);
            slider_parameter(GSPARAM(VIBRATO_DEPTH), "##VibratoDepth", 0.f, 2.f,
                             "%.2f");

            // vibrato speed
            ImGui::AlignTextToFramePadding();
            ImGui::Bullet();
            ImGui::Text("Speed");

            imguix::same_line_right_col();
            ImGui::SetNextItemWidth(-FLT_MIN);
            slider_parameter(GSPARAM(VIBRATO_SPEED), "##VibratoSpeed", 0.f, 3.f,
                             "×%.1f");

            // vibrato delay
            ImGui::AlignTextToFramePadding();
            ImGui::Bullet();
            ImGui::Text("Delay");

            imguix::same_line_right_col();
            ImGui::SetNextItemWidth(-FLT_MIN);
            slider_parameter(GSPARAM(VIBRATO_DELAY), "##VibratoDelay", 0.f,
                             50.f, "%.0f");

            // vibrato type
            ImGui::AlignTextToFramePadding();
            ImGui::Bullet();
            ImGui::Text("Type");

            combo_parameter(GSPARAM(VIBRATO_TYPE), "##VibratoType", nullptr,
                            "normal\0shaky\0");
        }
    }

    // note filter
    if (control->get_param(GSPARAM(ENABLE_NOTE_FILTER)) != 0.0) {
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                            ImGui::GetStyle().ItemInnerSpacing);
        ImGui::Text("Note Filt");

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.f, 0.f));
        ImGui::SameLine();
        if (ImGui::SmallButton("+##noteFiltMaximize")) {
            instr_tab.cur_page = INSTR_PAGE_NOTE_FILTER;
        }
        ImGui::PopStyleVar(2);

        imguix::same_line_right_col();
        instr_tab.filter_editor.draw("notefiltctl", control,
                                     widgets::FILTER_GROUP_NOTE,
                                     ImVec2(ImGui::GetContentRegionAvail().x,
                                            ImGui::GetFrameHeight() * 1.75f));
    }

    draw_audio_effect_parameters();
}

void instr_interface::draw_modulation_pad() {
    imguix::centered_text("Modulation");
}

//------------------------------------------------------------------------------
// synth type GUIs
//------------------------------------------------------------------------------

void instr_interface::draw_chip_gui1() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Wave");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    {
        param_id pid = SPARAM(CHIP, WAVEFORM);
        int p_wave = control->get_param(pid);
        const bbxs_param_info_s *p_info = bbxs_synth_param_info(
            control->get_synth_type(), BBXS_CHIP_PARAM_WAVEFORM);
        assert(p_info);
        const char **waveNames = p_info->enum_values;
        if (ImGui::Combo("##wave", &p_wave, waveNames, BBXS_CHIP_WAVE_COUNT)) {
            control->param_gesture_begin(pid);
            control->param_change(pid, (double)p_wave);
            control->param_gesture_end(pid);
        }
        param_item_controls(pid);
    }
}

void instr_interface::draw_chip_gui2() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Unison");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    {
        param_id pid = SPARAM(CHIP, UNISON);
        int p_unison = control->get_param(pid);
        const bbxs_param_info_s *p_info = bbxs_synth_param_info(
            control->get_synth_type(), BBXS_CHIP_PARAM_UNISON);
        assert(p_info);
        const char **unison_names = p_info->enum_values;
        if (ImGui::Combo("##unison", &p_unison, unison_names,
                         BBXS_UNISON_COUNT)) {
            control->param_gesture_begin(pid);
            control->param_change(pid, (double)p_unison);
            control->param_gesture_end(pid);
        }
        param_item_controls(pid);
    }
}

void instr_interface::draw_fm_gui() {
    // operator parameters
    static const char *name[] = {"1.", "2.", "3.", "4."};

    int p_algo = (int)control->get_param(SPARAM(FM, ALGORITHM));
    int p_freq[4] = {
        (int)control->get_param(SPARAM(FM, FREQ1)),
        (int)control->get_param(SPARAM(FM, FREQ2)),
        (int)control->get_param(SPARAM(FM, FREQ3)),
        (int)control->get_param(SPARAM(FM, FREQ4)),
    };
    int p_fdbk_type = (int)control->get_param(SPARAM(FM, FEEDBACK_TYPE));

    // algorithm
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Algorithm");

    imguix::same_line_right_col();
    float algo_end_x = ImGui::GetCursorPosX();
    ImGui::SetNextItemWidth(-FLT_MIN);

    {
        param_id pid = SPARAM(FM, ALGORITHM);
        const bbxs_param_info_s *p_info =
            bbxs_synth_param_info(BBXS_SYNTH_FM, BBXS_FM_PARAM_ALGORITHM);
        assert(p_info);
        const char **algo_names = p_info->enum_values;
        if (ImGui::Combo("##algo", &p_algo, algo_names, 13)) {
            control->param_gesture_begin(pid);
            control->param_change(pid, (double)p_algo);
            control->param_gesture_end(pid);
        }
        param_item_controls(pid);
    }

    // operator parameters
    for (int op = 0; op < 4; op++) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s", name[op]);
        ImGui::PushID(op);

        ImGui::SameLine();
        ImGui::SetNextItemWidth(algo_end_x - ImGui::GetCursorPosX() -
                                ImGui::GetStyle().ItemSpacing.x);
        // ImGui::Text("%i", gui->freq[op]);

        param_id pid = SPARAM(FM, FREQ1) + op * 2;
        int local_pid = pid & PARAM_LOCAL_INDEX_MASK;

        const bbxs_param_info_s *p_info =
            bbxs_synth_param_info(BBXS_SYNTH_FM, local_pid);
        assert(p_info);
        const char **freq_ratios = p_info->enum_values;

        if (ImGui::Combo("##freq", &p_freq[op], freq_ratios, BBXS_FM_FREQ_COUNT,
                         ImGuiComboFlags_HeightLargest)) {
            control->param_gesture_begin(pid);
            control->param_change(pid, p_freq[op]);
            control->param_gesture_end(pid);
        }
        param_item_controls(pid);

        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        slider_parameter(SPARAM(FM, VOLUME1) + op * 2, "##vol", 0.0f, 15.0f,
                         "%.0f");
        ImGui::PopID();
    }

    // feedback type
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Feedback");

    imguix::same_line_right_col();
    float feedback_end_x = ImGui::GetCursorPosX();
    ImGui::SetNextItemWidth(-FLT_MIN);
    {
        const bbxs_param_info_s *p_info =
            bbxs_synth_param_info(BBXS_SYNTH_FM, BBXS_FM_PARAM_FEEDBACK_TYPE);
        assert(p_info);
        const char **feedback_names = p_info->enum_values;
        param_id pid = SPARAM(FM, FEEDBACK_TYPE);

        if (ImGui::Combo("##fdbk", &p_fdbk_type, feedback_names,
                         BBXS_FM_FEEDBACK_TYPE_COUNT)) {
            control->param_gesture_begin(pid);
            control->param_change(pid, (double)p_fdbk_type);
            control->param_gesture_end(pid);
        }
        param_item_controls(pid);
    }

    // feedback volume
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Fdback Vol");

    imguix::same_line_right_col();
    ImGui::SetCursorPosX(feedback_end_x);
    ImGui::SetNextItemWidth(-FLT_MIN);
    slider_parameter(SPARAM(FM, FEEDBACK_VOLUME), "##vol", 0.0f, 15.0f, "%.0f");
}

void instr_interface::draw_noise_gui1() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Noise");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);

    param_id pid = SPARAM(NOISE, TYPE);
    int p_noise = control->get_param(pid);
    const bbxs_param_info_s *p_info =
        bbxs_synth_param_info(BBXS_SYNTH_NOISE, BBXS_NOISE_PARAM_TYPE);
    assert(p_info);
    const char **noise_names = p_info->enum_values;
    if (ImGui::Combo("##wave", &p_noise, noise_names, BBXS_NOISE_COUNT)) {
        control->param_gesture_begin(pid);
        control->param_change(pid, (double)p_noise);
        control->param_gesture_end(pid);
    }
    param_item_controls(pid);
}

void instr_interface::draw_noise_gui2() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Unison");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);

    param_id pid = SPARAM(NOISE, UNISON);
    int p_unison = control->get_param(pid);
    const bbxs_param_info_s *p_info =
        bbxs_synth_param_info(BBXS_SYNTH_NOISE, BBXS_NOISE_PARAM_UNISON);
    assert(p_info);
    const char **unison_names = p_info->enum_values;
    if (ImGui::Combo("##unison", &p_unison, unison_names, BBXS_UNISON_COUNT)) {
        control->param_gesture_begin(pid);
        control->param_change(pid, (double)p_unison);
        control->param_gesture_end(pid);
    }
    param_item_controls(pid);
}

void instr_interface::draw_pwm_gui() {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Pulse Width");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    slider_parameter(SPARAM(PULSE_WIDTH, WIDTH), "##pwm", BBXS_PULSE_WIDTH_MIN,
                     BBXS_PULSE_WIDTH_MAX, "%.0f");
}

void instr_interface::draw_supersaw_gui() {
    ImGui::PushItemWidth(-FLT_MIN);

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Dynamism");
    imguix::same_line_right_col();
    slider_parameter(SPARAM(SUPERSAW, DYNAMISM), "##dyn", 0.f,
                     BBXS_SUPERSAW_DYNAMISM_MAX, "%.0f");

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Spread");
    imguix::same_line_right_col();
    slider_parameter(SPARAM(SUPERSAW, SPREAD), "##spread", 0.f,
                     BBXS_SUPERSAW_SPREAD_MAX, "%.0f");

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Saw↔Pulse");
    imguix::same_line_right_col();
    slider_parameter(SPARAM(SUPERSAW, SHAPE), "##shape", 0.f,
                     BBXS_SUPERSAW_SHAPE_MAX, "%.0f");

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Pulse Width");
    imguix::same_line_right_col();
    slider_parameter(SPARAM(SUPERSAW, PULSE_WIDTH), "##width", 0.f,
                     BBXS_PULSE_WIDTH_MAX, "%.0f");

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

    param_id pid = SPARAM(HARMONICS, UNISON);
    int p_unison = control->get_param(pid);
    const bbxs_param_info_s *p_info = bbxs_synth_param_info(
        BBXS_SYNTH_HARMONICS, BBXS_HARMONICS_PARAM_UNISON);
    assert(p_info);
    const char **unison_names = p_info->enum_values;
    if (ImGui::Combo("##unison", &p_unison, unison_names, BBXS_UNISON_COUNT)) {
        control->param_gesture_begin(pid);
        control->param_change(pid, (double)p_unison);
        control->param_gesture_end(pid);
    }
    param_item_controls(pid);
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
    slider_parameter(SPARAM(PICKED_STRING, SUSTAIN), "##sus", 0.f,
                     BBXS_PICKED_STRING_SUSTAIN_MAX, "%.0f");

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Unison");

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);

    param_id pid = SPARAM(PICKED_STRING, UNISON);
    int p_unison = control->get_param(pid);
    const bbxs_param_info_s *p_info = bbxs_synth_param_info(
        BBXS_SYNTH_PICKED_STRING, BBXS_PICKED_STRING_PARAM_UNISON);
    assert(p_info);
    const char **unison_names = p_info->enum_values;
    if (ImGui::Combo("##unison", &p_unison, unison_names, BBXS_UNISON_COUNT)) {
        control->param_gesture_begin(pid);
        control->param_change(pid, (double)p_unison);
        control->param_gesture_end(pid);
    }
    param_item_controls(pid);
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

    param_id unison_pid = SPARAM(CUSTOM_CHIP, UNISON);
    int p_unison = control->get_param(unison_pid);
    const bbxs_param_info_s *p_info = bbxs_synth_param_info(
        BBXS_SYNTH_CUSTOM_CHIP, BBXS_CUSTOM_CHIP_PARAM_UNISON);
    assert(p_info);
    const char **unison_names = p_info->enum_values;
    if (ImGui::Combo("##unison", &p_unison, unison_names, BBXS_UNISON_COUNT)) {
        control->param_gesture_begin(unison_pid);
        control->param_change(unison_pid, (double)p_unison);
        control->param_gesture_end(unison_pid);
    }

    param_item_controls(unison_pid);
}

void instr_interface::apply_custom_chip_preset(int preset, int8_t *wave) {
    bbxs_context_s *bbxs_ctx = control->get_bbxs_ctx();
    bbxs_waveform_data_s waveform_data;
    bbxs_get_chip_waveform(bbxs_ctx, preset, true, &waveform_data);

    float wave_array[64];
    float *samples = waveform_data.samples;

    double max_value = DBL_TRUE_MIN;
    double min_value = DBL_MAX;
    double array_point = 0.0;
    double array_step = (waveform_data.length - 1) / 64.0;

    for (int i = 0; i < 64; ++i) {
        // Compute derivative to get original wave.
        int array_point_int = (int)array_point;
        wave_array[i] = (float)((samples[array_point_int] -
                                 samples[(array_point_int + 1)]) /
                                array_step);

        if ((double)wave_array[i] < min_value)
            min_value = (double)wave_array[i];

        if ((double)wave_array[i] > max_value)
            max_value = (double)wave_array[i];

        // Scale an any-size array to 64 elements.
        array_point += array_step;
    }

    for (int i = 0; i < 64; ++i) {
        float v = wave_array[i];

        // Change array range from Min~Max to 0~(Max-Min)
        v -= min_value;
        // Divide by (Max-Min) to get a range of 0~1,
        v /= (max_value - min_value);
        // then multiply by 48 to get 0~48,
        v *= 48.0;
        // then subtract 24 to get - 24~24
        v -= 24.0;
        // need to force integers
        v = ceilf(v);

        wave[i] = (std::int8_t)v;
    }
}