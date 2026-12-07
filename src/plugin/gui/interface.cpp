#include "interface.hpp"

#include <beepbox_synth.h>
#include <cstring>
#include <imgui/imgui.h>
#include <type_traits>

#include "../params.hpp"
#include "controller.hpp"
#include "imguix.hpp"
#include "param_macros.hpp"
#include "window.hpp"

using namespace bbxplug::gui;

// clang-format off
const char IMGUI_DEFAULT_INI[] =
    "[Window][WindowOverViewport_11111111]\n"
    "Pos=0,0\n"
    "Collapsed=0\n"
    "\n"
    "[Window][Instrument]\n"
    "Pos=0,0\n"
    "Collapsed=0\n"
    "DockId=0x08BD597D,0\n"
    "\n"
    "[Window][Control]\n"
    "Pos=0,0\n"
    "Collapsed=0\n"
    "DockId=0x08BD597D,1\n"
    "\n"
    "[Window][Presets]\n"
    "Pos=0,0\n"
    "Collapsed=0\n"
    "DockId=0x08BD597D,2\n"
    "\n"
    "[Window][Preferences]\n"
    "Pos=0,0\n"
    "Collapsed=0\n"
    "DockId=0x08BD597D,3\n"
    "\n"
    "[Window][Debug##Default]\n"
    "Pos=60,60\n"
    "Collapsed=0\n"
    "\n"
    "[Docking][Data]\n"
    "DockSpace ID=0x08BD597D Window=0x1BBC0F80 CentralNode=1 Selected=0xCFD073F6\n";
// clang-format on

interface::interface(gui::controller *controller, gui::window *window)
    : control(controller), window(window) {}

void interface::init_imgui() {
    ImGui::GetStyle().SeparatorTextAlign = ImVec2(0.5, 0.5);
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ImGui::LoadIniSettingsFromMemory(IMGUI_DEFAULT_INI);
}

void interface::event(plugwin::window_event ev) {
    switch (ev.type) {
    case plugwin::window_event::REALIZE:
        init_imgui();

    default:
        break;
    }
}

void interface::draw_tab_presets() { ImGui::SeparatorText("Presets"); }

void interface::draw_tab_control() { ImGui::SeparatorText("Plugin Control"); }

void interface::draw_tab_preferences() {
    ImGui::SeparatorText("Preferences");

    bool dummy = false;
    ImGui::Checkbox("More chip waves", &dummy);
    ImGui::Checkbox("More FM frequencies", &dummy);
    ImGui::Checkbox("More envelope presets", &dummy);
    ImGui::Checkbox("Custom envelopes", &dummy);
}

void interface::draw() {
    ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_NoUndocking);

    if (ImGui::Begin("Presets", nullptr, ImGuiWindowFlags_None))
        draw_tab_presets();
    ImGui::End();

    if (ImGui::Begin("Control", nullptr, ImGuiWindowFlags_None))
        draw_tab_control();
    ImGui::End();

    if (ImGui::Begin("Preferences", nullptr, ImGuiWindowFlags_None))
        draw_tab_preferences();
    ImGui::End();
}

void interface::param_item_controls(param_id id) {
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        ImVec2 mpos = ImGui::GetMousePos();
        window->show_host_context_menu(mpos.x, mpos.y, id);
    }
}

template <typename T>
static inline bool t_slider_parameter(controller *control,
                                      bbxplug::param_id param_id,
                                      const char *id, T v_min, T v_max,
                                      const char *fmt, bool normalized) {
    static_assert(std::is_same<T, int>() || std::is_same<T, float>());

    double v = control->get_param(param_id);
    float floatv = (float)v;
    if (normalized) {
        floatv = (float)(v_max - v_min) * floatv + v_min;
    }

    bool changed;

    if constexpr (std::is_same<T, int>()) {
        changed = false;
        int intv = (int)floatv;
        if (ImGui::SliderInt(id, &intv, v_min, v_max, fmt)) {
            floatv = (float)intv;
            changed = true;
        }
    } else if constexpr (std::is_same<T, float>()) {
        changed = ImGui::SliderFloat(id, &floatv, v_min, v_max, fmt);
    }

    if (ImGui::IsItemActivated()) control->param_gesture_begin(param_id);

    if (changed) {
        if (normalized) floatv = (floatv - v_min) / (v_max - v_min);
        control->param_change(param_id, (double)floatv);
    }

    if (ImGui::IsItemDeactivated()) control->param_gesture_end(param_id);

    return changed;
}

bool interface::slider_parameter(bbxplug::param_id param_id, const char *id,
                                 float v_min, float v_max, const char *fmt,
                                 bool normalized) {
    bool changed = t_slider_parameter<float>(control, param_id, id, v_min,
                                             v_max, fmt, normalized);
    param_item_controls(param_id);
    return changed;
}

bool interface::islider_parameter(bbxplug::param_id param_id, const char *id,
                                  int v_min, int v_max, const char *fmt,
                                  bool normalized) {
    bool changed = t_slider_parameter<int>(control, param_id, id, v_min, v_max,
                                           fmt, normalized);
    param_item_controls(param_id);
    return changed;
}

bool interface::vert_slider_parameter(bbxplug::param_id param_id,
                                      const char *id, ImVec2 size, float v_min,
                                      float v_max, const char *fmt,
                                      bool normalized) {
    double v = control->get_param(param_id);
    float floatv = (float)v;
    if (normalized) {
        floatv = (float)(v_max - v_min) * floatv + v_min;
    }

    bool changed = ImGui::VSliderFloat(id, size, &floatv, v_min, v_max, fmt);

    if (ImGui::IsItemActivated()) control->param_gesture_begin(param_id);

    if (changed) {
        if (normalized) floatv = (floatv - v_min) / (v_max - v_min);
        control->param_change(param_id, (double)floatv);
    }

    if (ImGui::IsItemDeactivated()) control->param_gesture_end(param_id);

    return changed;
}

bool interface::checkbox_parameter(bbxplug::param_id pid, const char *id,
                                   bool *new_value) {
    bool changed = false;
    bool v = control->get_param(pid) != 0.0;
    if (ImGui::Checkbox("##FastTwoNote", &v)) {
        changed = true;
        control->param_gesture_begin(pid);
        control->param_change(pid, v ? 1.0 : 0.0);
        control->param_gesture_end(pid);
    }
    if (new_value) *new_value = v;
    return changed;
}

void interface::draw_filter_page(widgets::filter_editor *editor,
                                 widgets::filter_group_id group) {}

void interface::draw_audio_effect_parameters() {
    // distortion
    if (IS_EFFECT_ENABLED(DISTORTION)) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Distortion");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        slider_parameter(FXPARAM(DISTORTION, POWER), "##distortionPower", 0.f,
                         BBXS_DISTORTION_MAX, "%0.f");
    }

    // bitcrusher
    if (IS_EFFECT_ENABLED(BITCRUSHER)) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Bit Crush");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        slider_parameter(FXPARAM(BITCRUSHER, BIT_QUANTIZATION),
                         "##bitCrushQuant", 0.f,
                         BBXS_BITCRUSHER_QUANTIZATION_MAX, "%0.f");

        ImGui::AlignTextToFramePadding();
        ImGui::Text("Freq Crush");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        slider_parameter(FXPARAM(BITCRUSHER, FREQ_QUANTIZATION),
                         "##bitCrushFreqQuant", 0.f, BBXS_BITCRUSHER_FREQ_MAX,
                         "%0.f");

        static constexpr const char *KEYS[] = {
            "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Base Pitch");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        combo_parameter(CPARAM(SONG_INFO, BASE_KEY), "##SongBaseKey", nullptr,
                        KEYS, 12);
    }

    // chorus
    if (IS_EFFECT_ENABLED(CHORUS)) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Chorus");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        slider_parameter(FXPARAM(CHORUS, CHORUS), "##chorus", 0.f,
                         BBXS_CHORUS_MAX, "%.0f");
    }

    // echo
    if (IS_EFFECT_ENABLED(ECHO)) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Echo");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        slider_parameter(FXPARAM(ECHO, SUSTAIN), "##echoSustain", 0.f,
                         BBXS_ECHO_SUSTAIN_MAX, "%.0f");

        ImGui::AlignTextToFramePadding();
        ImGui::Text("Echo Delay");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        slider_parameter(FXPARAM(ECHO, DELAY), "##echoDelay", 0.f,
                         BBXS_ECHO_DELAY_MAX, "%.0f");
    }

    // reverb
    if (IS_EFFECT_ENABLED(REVERB)) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Reverb");
        imguix::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        slider_parameter(FXPARAM(REVERB, REVERB), "##reverb", 0.f,
                         BBXS_REVERB_MAX, "%.0f");
    }
}