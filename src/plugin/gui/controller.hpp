#pragma once
#include <beepbox_synth.h>
#include <cstdint>
#include <plugwin/window.hpp>
#include <unordered_map>
#include <vector>
#include <clap/clap.h>

#include "../audio/device.hpp"
#include "../concurrent_queue.hpp"
#include "../log_source.hpp"
#include "../params.hpp"


namespace bbxplug::gui {

enum event_type : uint8_t {
    EVENT_TYPE_PARAM_CHANGE,
    EVENT_TYPE_PARAM_GESTURE_BEGIN,
    EVENT_TYPE_PARAM_GESTURE_END,
    EVENT_TYPE_ADD_ENVELOPE,
    EVENT_TYPE_REMOVE_ENVELOPE,
    EVENT_TYPE_MODIFY_ENVELOPE,
    EVENT_TYPE_UPDATE_EXSTATE,
    EVENT_TYPE_RESYNC
};

struct event_data {
    event_type type;

    union {
        struct {
            param_id param_id;
            double value;
        } param_value;

        struct {
            param_id param_id;
        } gesture;

        struct {
            uint32_t index;
        } envelope_removal;

        struct {
            uint32_t index;
            bbxs_envelope_s envelope;
        } modify_envelope;

        struct {
            uint8_t module_index;
            bool active_state;
        } update_module;

        // gui_event_exstate_s *exstate;
    };
};

class controller : public log_source {
  public:
    controller(const clap_host_t *host, audio::device *device, bbxs_context_s *bbxs_ctx);

    void sync_plugin_state();
    void idle();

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

    concurrent_queue<event_data, 128> gui_to_plugin;

  protected:
    const clap_host_t *const host;
    audio::device *const device;

    bool send_event_to_plugin(const event_data &event);

    bbxs_synth_type_e synth_type = (bbxs_synth_type_e)-1;
    std::unordered_map<param_id, double> params;

    // when gui_to_plugin gets backed up, events get put into this list. this
    // list tries to flush whenever idle is called.
    std::vector<event_data> gui_to_plugin_overflow;
};

} // namespace bbxplug::gui