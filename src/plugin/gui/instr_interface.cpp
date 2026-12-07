#include "instr_interface.hpp"

#include <beepbox_synth.h>
#include <cfloat>
#include <cmath>
#include <imgui/imgui.h>

#include "../params.hpp"
#include "imguix.hpp"
#include "param_macros.hpp"

using namespace bbxplug::gui;

instr_interface::instr_interface(gui::controller *controller,
                                 gui::window *window)
    : interface(controller, window) {}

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

void instr_interface::get_envelope_targets(
    std::vector<bbxs_envelope_compute_index_e> &targets) const {
    targets.clear();
    targets.push_back(BBXS_ENV_INDEX_NONE);
    targets.push_back(BBXS_ENV_INDEX_NOTE_VOLUME);

    size_t size;
    const bbxs_envelope_compute_index_e *inst_targets =
        bbxs_synth_envelope_targets(control->get_synth_type(), &size);
    targets.reserve(targets.size() + size);

    for (size_t i = 0; i < size; i++)
        targets.push_back(inst_targets[i]);

    if (control->get_param(GSPARAM(ENABLE_PITCH_SHIFT)))
        targets.push_back(BBXS_ENV_INDEX_PITCH_SHIFT);

    if (control->get_param(GSPARAM(ENABLE_DETUNE)))
        targets.push_back(BBXS_ENV_INDEX_DETUNE);

    if (control->get_param(GSPARAM(ENABLE_VIBRATO)))
        targets.push_back(BBXS_ENV_INDEX_VIBRATO_DEPTH);

    if (control->get_param(GSPARAM(ENABLE_NOTE_FILTER))) {
        targets.push_back(BBXS_ENV_INDEX_NOTE_FILTER_ALL_FREQS);

        for (int i = 0; i < BBXS_FILTER_GROUP_COUNT; i++) {
            int filt_type =
                (int)control->get_param(GSPARAM(NOTE_FILTER_TYPE0) + i * 3);
            if (filt_type != BBXS_FILTER_TYPE_OFF) {
                int target = BBXS_ENV_INDEX_NOTE_FILTER_FREQ0 + i;
                targets.push_back((bbxs_envelope_compute_index_e)target);
            }
        }
    }
}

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
    combo_parameter(CPARAM(SYNTH, TYPE), "##gentype", nullptr, types,
                    BBXS_SYNTH_COUNT);

    // volume
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Volume");
    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    islider_parameter(PARAM(VOLUME, BBXS_VOLUME_PARAM_VOLUME), "##volume", -25,
                      25);

    // panning
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Panning");
    ImGui::SameLine();
    if (imguix::small_arrow_button("PanningArrowButton",
                                   instr_tab.show_pan_delay ? ImGuiDir_Up
                                                            : ImGuiDir_Down))
        instr_tab.show_pan_delay = !instr_tab.show_pan_delay;

    imguix::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    islider_parameter(PARAM(PANNING, BBXS_PANNING_PARAM_PAN), "##panning", 0,
                      BBXS_PAN_VALUE_MAX);

    // pan delay
    if (instr_tab.show_pan_delay) {
        ImGui::AlignTextToFramePadding();
        ImGui::Bullet();
        ImGui::Text("Delay");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        islider_parameter(PARAM(PANNING, BBXS_PANNING_PARAM_PAN_DELAY),
                          "##panDelay", 0, BBXS_PAN_DELAY_MAX);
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
    draw_control_panel();
}

void instr_interface::draw_envelope_editor() {
    imguix::centered_text("Envelopes");

    ImGuiStyle &style = ImGui::GetStyle();
    std::vector<bbxs_envelope_s> &envelopes = control->envelopes;

    if (control->get_envelope_count() < BBXS_MAX_ENVELOPE_COUNT) {
        ImGui::SameLine();
        // why do i need to subtract one pixel
        ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x -
                             ImGui::GetFrameHeight() - 1);

        if (ImGui::Button("+##AddEnvelope", ImVec2(ImGui::GetFrameHeight(),
                                                   ImGui::GetFrameHeight()))) {
            control->add_envelope();
        }
    }

    bbxs_synth_type_e syn_type = control->get_synth_type();
    const char **curve_names = bbxs_envelope_curve_preset_names();

    for (int env_idx = 0; env_idx < envelopes.size(); env_idx++) {
        bbxs_envelope_s env = control->get_envelope(env_idx);
        bool is_env_dirty = false;

        const char *env_target_str = bbxs_envelope_index_name(env.index);
        assert(env_target_str);

        ImGui::PushID(env_idx);

        // there will be a square deletion button at the right side of each
        // line. then, i want to have each combobox take half of the available
        // content width, and also have X spacing inbetween all items be the
        // same as inner spacing X
        float item_width =
            (ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() -
             style.ItemInnerSpacing.x * 2) /
            2.f;
        ImGui::PushStyleVar(
            ImGuiStyleVar_ItemSpacing,
            ImVec2(style.ItemInnerSpacing.x, style.ItemSpacing.y));

        // envelope target combobox
        ImGui::SetNextItemWidth(item_width);
        if (ImGui::BeginCombo("##target", env_target_str)) {
            std::vector<bbxs_envelope_compute_index_e> targets;
            get_envelope_targets(targets);

            for (int i = 0; i < targets.size(); i++) {
                const char *name = bbxs_envelope_index_name(targets[i]);
                assert(name);

                bool is_selected = env.index == targets[i];
                if (ImGui::Selectable(name, is_selected)) {
                    env.index = targets[i];
                    is_env_dirty = true;
                }

                if (is_selected) ImGui::SetItemDefaultFocus();
            }

            ImGui::EndCombo();
        }

        // envelope curve preset combobox
        ImGui::SetNextItemWidth(item_width);
        ImGui::SameLine();
        if (ImGui::BeginCombo("##curve", curve_names[env.curve_preset])) {
            for (int i = 0; i < BBXS_ENVELOPE_CURVE_PRESET_COUNT; i++) {
                bool is_selected = env.curve_preset == i;
                if (ImGui::Selectable(curve_names[i], is_selected)) {
                    env.curve_preset = i;
                    is_env_dirty = true;
                }

                if (is_selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        // envelope deletion button
        ImGui::SameLine();
        if (ImGui::Button("×", ImVec2(ImGui::GetFrameHeight(),
                                      ImGui::GetFrameHeight()))) {
            control->remove_envelope(env_idx--);
            // don't want to modify a deleted envelope...
            is_env_dirty = false;
        }

        ImGui::PopID();
        ImGui::PopStyleVar();

        if (is_env_dirty) {
            control->update_envelope(env_idx, env);
        }
    }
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

        islider_parameter(GSPARAM(PITCH_SHIFT), "##Pitch Shift", -12, 12);
    }

    // detune
    if (control->get_param(GSPARAM(ENABLE_DETUNE)) != 0.0) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Detune");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);

        islider_parameter(GSPARAM(DETUNE), "##Detune", -200, 200);
    }

    // vibrato
    if (control->get_param(GSPARAM(ENABLE_VIBRATO)) != 0.0) {
        static const char *vibrato_presets[] = {"none",  "light", "delayed",
                                                "heavy", "shaky", "custom"};

        ImGui::AlignTextToFramePadding();
        ImGui::Text("Vibrato");
        ImGui::SameLine();
        if (imguix::small_arrow_button(
                "VibratoArrowButton",
                instr_tab.show_vibrato_params ? ImGuiDir_Up : ImGuiDir_Down))
            instr_tab.show_vibrato_params = !instr_tab.show_vibrato_params;

        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        combo_parameter(GSPARAM(VIBRATO_PRESET), "##VibratoPreset", nullptr,
                        vibrato_presets, 6);

        // show custom vibrato
        if (instr_tab.show_vibrato_params) {
            bool changed = false;

            // vibrato depth
            ImGui::AlignTextToFramePadding();
            ImGui::Bullet();
            ImGui::Text("Depth");

            imguix::same_line_right_col();
            ImGui::SetNextItemWidth(-FLT_MIN);
            changed |= slider_parameter(GSPARAM(VIBRATO_DEPTH),
                                        "##VibratoDepth", 0.f, 2.f, "%.2f");

            // vibrato speed
            ImGui::AlignTextToFramePadding();
            ImGui::Bullet();
            ImGui::Text("Speed");

            imguix::same_line_right_col();
            ImGui::SetNextItemWidth(-FLT_MIN);
            changed |= slider_parameter(GSPARAM(VIBRATO_SPEED),
                                        "##VibratoSpeed", 0.f, 3.f, "×%.1f");

            // vibrato delay
            ImGui::AlignTextToFramePadding();
            ImGui::Bullet();
            ImGui::Text("Delay");

            imguix::same_line_right_col();
            ImGui::SetNextItemWidth(-FLT_MIN);
            changed |= islider_parameter(GSPARAM(VIBRATO_DELAY),
                                         "##VibratoDelay", 0, 50);

            // vibrato type
            ImGui::AlignTextToFramePadding();
            ImGui::Bullet();
            ImGui::Text("Type");

            imguix::same_line_right_col();
            ImGui::SetNextItemWidth(-FLT_MIN);
            changed |= combo_parameter(GSPARAM(VIBRATO_TYPE), "##VibratoType",
                                       nullptr, "normal\0shaky\0");

            if (changed) {
                // set preset to custom, but don't notify plugin. the plugin
                // will handle the change itself.
                control->param_change(GSPARAM(VIBRATO_PRESET),
                                      BBXS_VIBRATO_PRESET_CUSTOM, false);
            }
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

    ImDrawList *draw_list = ImGui::GetWindowDrawList();
    float slider_label_y = ImGui::GetCursorScreenPos().y;

    // make space for the X and Y labels of the vertical sliders
    ImGui::NewLine();

    ImGuiStyle &style = ImGui::GetStyle();

    float pad_height = ImGui::GetTextLineHeight() * 10.f;
    float slider_width = (ImGui::GetContentRegionAvail().x - pad_height) / 2.f -
                         style.ItemSpacing.x;

    // x slider
    float label_x;
    label_x = ImGui::GetCursorScreenPos().x +
              (slider_width - ImGui::CalcTextSize("X").x) / 2.f;
    draw_list->AddText(ImVec2(label_x, slider_label_y),
                       ImGui::GetColorU32(ImGuiCol_Text), "X");
    vert_slider_parameter(GSPARAM(MOD_X), "##X",
                          ImVec2(slider_width, pad_height), 0.f, 1.f);
    ImGui::SameLine();

    // y slider
    label_x = ImGui::GetCursorScreenPos().x +
              (slider_width - ImGui::CalcTextSize("Y").x) / 2.f;
    draw_list->AddText(ImVec2(label_x, slider_label_y),
                       ImGui::GetColorU32(ImGuiCol_Text), "Y");
    vert_slider_parameter(GSPARAM(MOD_Y), "##Y",
                          ImVec2(slider_width, pad_height), 0.f, 1.f);

    // the pad
    ImGui::SameLine();
    ImVec2 pad_size = ImVec2(pad_height, pad_height);

    // ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - padWidth) / 2.f
    // + ImGui::GetStyle().WindowPadding.x);
    ImVec2 pad_tl = ImGui::GetCursorScreenPos();
    ImVec2 pad_br = ImVec2(pad_tl.x + pad_size.x, pad_tl.y + pad_size.y);
    ImGui::InvisibleButton("modpad", pad_size);

    // pad controls
    if (ImGui::IsItemActivated()) {
        control->param_gesture_begin(GSPARAM(MOD_X));
        control->param_gesture_begin(GSPARAM(MOD_Y));
    }

    if (ImGui::IsItemActive()) {
        ImVec2 mouse_pos = ImGui::GetMousePos();
        float new_x = util::clamp((mouse_pos.x - pad_tl.x) / pad_size.x);
        float new_y = util::clamp((pad_br.y - mouse_pos.y) / pad_size.y);

        control->param_change(GSPARAM(MOD_X), (double)new_x);
        control->param_change(GSPARAM(MOD_Y), (double)new_y);
    }

    if (ImGui::IsItemDeactivated()) {
        control->param_gesture_end(GSPARAM(MOD_X));
        control->param_gesture_end(GSPARAM(MOD_Y));
    }

    // draw pad label
    label_x = pad_tl.x + (pad_size.x - ImGui::CalcTextSize("Pad").x) / 2.f;
    draw_list->AddText(ImVec2(label_x, slider_label_y),
                       ImGui::GetColorU32(ImGuiCol_Text), "Pad");

    // draw pad graphics
    draw_list->AddRectFilled(pad_tl, pad_br,
                             ImGui::GetColorU32(ImGuiCol_FrameBg));
    draw_list->AddCircleFilled(
        ImVec2(control->get_param(GSPARAM(MOD_X)) * pad_size.x + pad_tl.x,
               pad_br.y - control->get_param(GSPARAM(MOD_Y)) * pad_size.y),
        4.f, ImGui::GetColorU32(ImGuiCol_ButtonHovered));
}

void instr_interface::draw_control_panel() {
    imguix::centered_text("Plugin Control");

    ImGui::PushItemWidth(-FLT_MIN);

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Gain");
    imguix::same_line_right_col();
    slider_parameter(CPARAM(GENERAL, GAIN), "##gain", -10.f, 10.f, "%.3f dB");

    bool use_song_tempo;
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Song Tempo");
    imguix::same_line_right_col();
    checkbox_parameter(CPARAM(SONG_INFO, USE_SONG_TEMPO), "##useTempo",
                       &use_song_tempo);

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Tempo");
    imguix::same_line_right_col();

    if (!use_song_tempo) {
        islider_parameter(CPARAM(SONG_INFO, TEMPO), "##tempo", 30.0, 500.0);
    } else {
        int song_tempo = (int)control->get_song_tempo();
        ImGui::BeginDisabled();
        ImGui::SliderInt("##tempo", &song_tempo, 30.0, 500.0);
        ImGui::EndDisabled();
    }

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Tempo Mult.");
    imguix::same_line_right_col();
    slider_parameter(CPARAM(SONG_INFO, MULTIPLIER), "##tempomult", 0.0, 10.0,
                     "×%.1f");

    ImGui::PopItemWidth();
}