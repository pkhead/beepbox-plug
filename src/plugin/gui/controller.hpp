#pragma once
#include <beepbox_synth.h>
#include <plugwin/window.hpp>
#include <unordered_map>
#include <vector>

#include "../audio/device.hpp"
#include "../log_source.hpp"
#include "../params.hpp"
#include "../util.hpp"

namespace bbxplug::gui {

class interface; // forward declaration. see "interface.hpp"

class controller : public log_source {
  public:
    controller(audio::device *device, bbxs_context_s *bbxs_ctx);

    void sync_plugin_state();

    inline audio::device *get_device() const { return device; }
    inline bbxs_synth_type_e get_synth_type() const { return synth_type; }

    inline double get_param(param_id id) {
        const auto &it = params.find(id);
        if (it == params.end()) return NAN;
        return it->second;
    }

    void param_gesture_begin(param_id id);
    void param_change(param_id id, double new_value);
    void param_gesture_end(param_id id);
    void show_host_context_menu(int mouse_x, int mouse_y, param_id param);

    std::vector<bbxs_envelope_s> envelopes;

  protected:
    audio::device *const device;

    bbxs_synth_type_e synth_type = (bbxs_synth_type_e)-1;
    std::unordered_map<param_id, double> params;
};

} // namespace bbxplug::gui