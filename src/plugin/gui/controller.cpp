#include <cstring>
#include <imgui/imgui.h>

#include "../util.hpp"
#include "interface.hpp"

using namespace bbxplug::gui;

controller::controller(const clap_host_t *host, audio::device *device,
                       bbxs_context_s *bbxs_context)
    : host(host), device(device) {
    sync_plugin_state();

    envelopes.reserve(BBXS_MAX_ENVELOPE_COUNT);

    // gui->control.popupContextMenu = params->show_context_menu;
    // gui->control.pluginUserdata = params->userdata;
}

void controller::sync_plugin_state() {
    assert(device);
    assert(device->get_type() == audio::device::TYPE_SYNTH);
    bbxs_synth_s *synth = (bbxs_synth_s *)device->get_bbxs_object();
    synth_type = bbxs_synth_type(synth);

    // initialize parameters
    params.clear();
    for (uint32_t i = 0; i < device->param_count(); i++) {
        param_id id = device->get_param_id(i);
        if (id == INVALID_PARAMETER_ID) continue;

        double v;
        if (!device->get_param(id, &v, nullptr)) {
            BBXPLUG_LOG_ERROR(
                "interface::sync_plugin_state: error reading param %u", i);
            continue;
        }

        params[id] = v;
    }

    // initialize envelopes
    envelopes.clear();
    envelopes.resize(bbxs_synth_envelope_count(synth));
    memcpy(envelopes.data(), bbxs_synth_get_envelope(synth, 0),
           sizeof(bbxs_envelope_s) * envelopes.size());

    /*
    switch (inst_type) {
    case BBXS_SYNTH_CUSTOM_CHIP:
        assert(bbxs_synth_get_exstate_size(inst_type) == sizeof(chipWave));
        bbxs_synth_get_exstate(synth, (void *)chipWave);
        break;

    default: break;
    }
    */
}

bool controller::send_event_to_plugin(const event_data &event) {
    bool ret;
    if (!(ret = gui_to_plugin.enqueue(event))) {
        if (gui_to_plugin_overflow.size() >= 512) {
            BBXPLUG_LOG_ERROR("gui_to_plugin message queue overflow exceeded");
        } else {
            gui_to_plugin_overflow.push_back(event);
        }
    }

    // request process in case plugin is sleeping
    if (host->request_process) host->request_process(host);
    return ret;
}

void controller::param_gesture_begin(param_id id) {
    send_event_to_plugin({
        .type = EVENT_TYPE_PARAM_GESTURE_BEGIN,
        .gesture = {.param_id = id},
    });
}

void controller::param_change(param_id id, double new_value) {
    auto it = params.find(id);
    if (it == params.end()) {
        BBXPLUG_LOG_ERROR("controller::param_change: invalid id %u", id);
        return;
    }

    send_event_to_plugin({
        .type = EVENT_TYPE_PARAM_CHANGE,
        .param_value = {.param_id = id, .value = new_value},
    });
    it->second = new_value;
}

void controller::param_gesture_end(param_id id) {
    send_event_to_plugin({
        .type = EVENT_TYPE_PARAM_GESTURE_END,
        .gesture = {.param_id = id},
    });
}

void controller::idle() {
    // flush gui_to_plugin overflow queue
    while (gui_to_plugin_overflow.size() != 0) {
        event_data &ev = gui_to_plugin_overflow.back();
        if (!gui_to_plugin.enqueue(ev))
            break;

        gui_to_plugin_overflow.pop_back();
    }
}

void controller::show_host_context_menu(int mouse_x, int mouse_y,
                                        param_id param) {
    BBXPLUG_LOG_WARN("controller::show_host_context_menu: not yet implemented");
}