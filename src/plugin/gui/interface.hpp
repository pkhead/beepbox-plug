#pragma once
#include <clap/clap.h>
#include <plugwin/window.hpp>

#include "../audio/device.hpp"
#include "../log_source.hpp"
#include "controller.hpp"

namespace bbxplug::gui {

class interface : public plugwin::window, public log_source {
  public:
    interface(const clap_plugin_t *plugin, const clap_host_t *host,
              audio::device *inst, bbxs_context_s *bb_context);
    ~interface();

    virtual void event(plugwin::window_event event) override;
    virtual void draw() override;

    void update_color(clap_color_t color);
    void sync_plugin_state();

    inline audio::device *get_device() const { return audio_dev; }

    gui::controller controller;

  private:
    void setup_graphics();
    audio::device *const audio_dev;
};

} // namespace bbxplug::gui