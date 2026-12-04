#include <cstring>
#include <imgui/imgui.h>

#include "../util.hpp"
#include "interface.hpp"

using namespace bbxplug::gui;

controller::controller(audio::device *device, bbxs_context_s *bbxs_context)
    : device(device) {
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

void controller::param_gesture_begin(param_id id) {}

void controller::param_change(param_id id, double new_value) {
    auto it = params.find(id);
    if (it == params.end()) {
        BBXPLUG_LOG_ERROR("controller::param_change: invalid id %u", id);
        return;
    }

    it->second = new_value;
    // TODO: send parameter change to plugin
}

void controller::param_gesture_end(param_id id) {}

void controller::show_host_context_menu(int mouse_x, int mouse_y,
                                        param_id param) {
    BBXPLUG_LOG_WARN("controller::show_host_context_menu: not yet implemented");
}