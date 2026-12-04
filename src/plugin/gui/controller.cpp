#include "controller.hpp"

#include "interface.hpp"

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
    "DockSpace ID=0x08BD597D Window=0x1BBC0F80 CentralNode=1 Selected=0x6A4695A4\n";
// clang-format on

controller::controller(gui::interface *interface) : interface(interface) {}

void controller::init_imgui() {
    ImGui::GetStyle().SeparatorTextAlign = ImVec2(0.5, 0.5);
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ImGui::LoadIniSettingsFromMemory(IMGUI_DEFAULT_INI);
}

void controller::event(plugwin::window_event ev) {
    switch (ev.type) {
    case plugwin::window_event::REALIZE:
        init_imgui();

    default:
        break;
    }
}

void controller::draw() {
    ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_NoUndocking);

    if (ImGui::Begin("Instrument", nullptr, ImGuiWindowFlags_None)) {
        ImGui::SeparatorText("Instrument");
    }
    ImGui::End();

    if (ImGui::Begin("Presets", nullptr, ImGuiWindowFlags_None)) {
        ImGui::SeparatorText("Presets");
    }
    ImGui::End();

    if (ImGui::Begin("Control", nullptr, ImGuiWindowFlags_None)) {
        ImGui::SeparatorText("Plugin Control");
    }
    ImGui::End();

    if (ImGui::Begin("Preferences", nullptr, ImGuiWindowFlags_None)) {
        ImGui::SeparatorText("Preferences");

        if (ImGui::Button("Save ini")) {
            ImGui::SaveIniSettingsToDisk("imgui.ini");
        }
    }
    ImGui::End();
}

void controller::sync() {}