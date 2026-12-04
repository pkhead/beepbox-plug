#pragma once
#include <plugwin/window.hpp>

#include "../util.hpp"

namespace bbxplug::gui {

class interface; // forward declaration. see "interface.hpp"

class controller {
  public:
    controller(gui::interface *interface);

    void event(plugwin::window_event ev);
    void draw();
    void sync();

    bool use_custom_color = false;
    util::color custom_color;

  protected:
    gui::interface *const interface;

    void init_imgui();
};

} // namespace bbxplug::gui