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

    virtual void event(plugwin::window_event event) override;
    virtual void draw() override;

    void update_color(clap_color_t color);

  private:
    void setup_graphics();
};

} // namespace bbxplug::gui