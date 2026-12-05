#pragma once
#include <clap/clap.h>
#include <plugwin/window.hpp>

#include "../audio/device.hpp"
#include "controller.hpp"
#include "interface.hpp"

namespace bbxplug::gui {

class window : public plugwin::window {
  public:
    window(const clap_plugin_t *plugin, const clap_host_t *host,
           audio::device *inst, bbxs_context_s *bb_context);
    ~window();

    gui::controller controller;
    gui::interface *interface;
    const clap_host_t *const clap_host;

    virtual void event(plugwin::window_event event) override;
    virtual void draw() override;

    void update_color(clap_color_t color);
    void show_host_context_menu(int pos_x, int pos_y, param_id param);

  private:
    void setup_graphics();
};

} // namespace bbxplug::gui