#include "controller.hpp"

#include <beepbox_synth.h>
#include <imgui/imgui.h>

#include "../params.hpp"
#include "interface.hpp"
#include "widgets.hpp"


#define CPARAM(MODULE, NAME) BBXPLUG_CTLPARAM(MODULE, NAME)
#define PARAM(MODULE, NAME) param_global_id(bbxplug::MODULE_##MODULE, NAME)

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

interface::interface(gui::controller *controller) : control(controller) {}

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

void interface::draw_tab_instrument() {
    widgets::close_button("CloseTab");
    ImGui::SameLine();
    ImGui::SeparatorText("Instrument");

    // type
    static const char *types[BBXS_SYNTH_COUNT] = {
        "chip wave", "pulse width", "supersaw",    "harmonics", "picked string",
        "spectrum",  "FM",          "custom chip", "noise"};

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Type");

    widgets::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    int curType = CPARAM(SYNTH, TYPE);
    if (ImGui::Combo("##gentype", &curType, types, BBXS_SYNTH_COUNT)) {
        control->param_gesture_begin(CPARAM(SYNTH, TYPE));
        control->param_change(CPARAM(SYNTH, TYPE), (double)curType);
        control->param_gesture_end(CPARAM(SYNTH, TYPE));
    }

    // volume
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Volume");
    widgets::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    slider_parameter(PARAM(VOLUME, BBXS_VOLUME_PARAM_VOLUME), "##volume", -25.0,
                     25.0, "%.0f");

    // panning
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Panning");
    ImGui::SameLine();
    if (widgets::small_arrow_button("PanningArrowButton", ImGuiDir_Down))
        instr_page.show_pan_delay = !instr_page.show_pan_delay;

    widgets::same_line_right_col();
    ImGui::SetNextItemWidth(-FLT_MIN);
    slider_parameter(PARAM(PANNING, BBXS_PANNING_PARAM_PAN), "##panning", 0.f,
                     BBXS_PAN_VALUE_MAX, "%.0f");

    // pan delay
    if (instr_page.show_pan_delay) {
        ImGui::AlignTextToFramePadding();
        ImGui::Bullet();
        ImGui::Text("Delay");
        widgets::same_line_right_col();
        ImGui::SetNextItemWidth(-FLT_MIN);
        slider_parameter(PARAM(PANNING, BBXS_PANNING_PARAM_PAN_DELAY),
                         "##panDelay", 0.f, BBXS_PAN_DELAY_MAX, "%.0f");
    }
}

void interface::draw_tab_presets() { ImGui::SeparatorText("Presets"); }

void interface::draw_tab_control() { ImGui::SeparatorText("Plugin Control"); }

void interface::draw_tab_preferences() { ImGui::SeparatorText("Preferences"); }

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

    // create this last so that, on initialization, imgui will focus this window
    if (ImGui::Begin("Instrument", nullptr, ImGuiWindowFlags_None))
        draw_tab_instrument();
    ImGui::End();
}

void interface::param_item_controls(param_id id) {}

double interface::slider_parameter(bbxplug::param_id param_id, const char *id,
                                    float v_min, float v_max, const char *fmt,
                                    bool normalized) {
    double v = control->get_param(param_id);
    float floatv = (float)v;
    if (normalized) {
        floatv = (v_max - v_min) * floatv + v_min;
    }

    bool changed;

    // if format is "%.0f", use an int slider instead of a float. this is
    // because ImGui will sometimes display -0 instead of 0 which is
    // undesirable.
    if (!std::strcmp(fmt, "%.0f")) {
        int iv_min = (int)ceil(v_min);
        int iv_max = (int)floor(v_max);
        int intv = (int)floatv;
        changed = false;
        if (ImGui::SliderInt(id, &intv, iv_min, iv_max)) {
            floatv = (float)intv;
            changed = true;
        }
    } else {
        changed = ImGui::SliderFloat(id, &floatv, v_min, v_max, fmt);
    }

    if (ImGui::IsItemActivated()) {
        control->param_gesture_begin(param_id);
    }

    if (changed) {
        if (normalized) floatv = (floatv - v_min) / (v_max - v_min);
        control->param_change(param_id, (double)floatv);
    }

    if (ImGui::IsItemDeactivated()) {
        control->param_gesture_end(param_id);
    }

    param_item_controls(param_id);
    return changed;
}