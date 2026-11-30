#include "controller.hpp"

#include "interface.hpp"


using namespace bbxplug::gui;

controller::controller(gui::interface *interface) : interface(interface) {}

void controller::event(plugwin::window_event ev) {}
void controller::draw() {}
void controller::sync() {}