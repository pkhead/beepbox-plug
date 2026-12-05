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

    param_dirty_list_capacity = device->param_count();
    param_dirty_list = new param_dirty_list_entry[param_dirty_list_capacity];
    param_dirty_list_count = 0;
    for (int i = 0; i < param_dirty_list_capacity; i++) {
        param_id id = device->get_param_id(i);
        if (id == INVALID_PARAMETER_ID) continue;

        param_dirty_list[param_dirty_list_count].id = id;
        param_dirty_list[param_dirty_list_count].is_dirty.store(
            false, std::memory_order_release);
        param_dirty_list_count++;
    }

    // gui->control.popupContextMenu = params->show_context_menu;
    // gui->control.pluginUserdata = params->userdata;
}

controller::~controller() { delete[] param_dirty_list; }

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

bool controller::enqueue_out_event(const event_data &event) {
    bool ret;
    if (!(ret = out_events.enqueue(event))) {
        if (out_events_overflow.size() >= 512) {
            BBXPLUG_LOG_ERROR("gui_to_plugin message queue overflow exceeded");
        } else {
            out_events_overflow.push_back(event);
        }
    }

    // request process in case plugin is sleeping
    if (host->request_process) host->request_process(host);
    return ret;
}

void controller::param_gesture_begin(param_id id) {
    enqueue_out_event({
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

    enqueue_out_event({
        .type = EVENT_TYPE_PARAM_CHANGE,
        .param_value = {.param_id = id, .value = new_value},
    });
    it->second = new_value;
}

void controller::param_gesture_end(param_id id) {
    enqueue_out_event({
        .type = EVENT_TYPE_PARAM_GESTURE_END,
        .gesture = {.param_id = id},
    });
}

bool controller::idle() {
    bool needs_redraw = false;

    // flush gui_to_plugin overflow queue
    while (out_events_overflow.size() != 0) {
        event_data &ev = out_events_overflow.back();
        if (!out_events.enqueue(ev)) break;

        out_events_overflow.pop_back();
    }

    // full resync on request
    if (is_resync_requested.exchange(false, std::memory_order_acquire)) {
        for (int i = 0; i < param_dirty_list_count; i++)
            param_dirty_list[i].is_dirty.store(false,
                                               std::memory_order_relaxed);

        sync_plugin_state();
        needs_redraw = true;
    }

    // update parameters from plugin
    for (int i = 0; i < param_dirty_list_count; i++) {
        param_dirty_list_entry &e = param_dirty_list[i];
        if (e.is_dirty.exchange(false, std::memory_order_acquire)) {
            BBXPLUG_LOG_INFO("controller::idle: update param %i", e.id);
            auto it = params.find(e.id);
            if (it == params.end()) {
                BBXPLUG_LOG_ERROR("controller::idle: invalid param id %u",
                                  e.id);
                continue;
            }

            double value;
            if (!device->get_param(e.id, &value, nullptr)) {
                BBXPLUG_LOG_ERROR("controller::idle: could not set param %u",
                                  e.id);
                continue;
            }

            it->second = value;
            needs_redraw = true;
        }
    }

    return needs_redraw;
}

void controller::mark_param_dirty(param_id id) {
    for (int i = 0; i < param_dirty_list_count; i++) {
        param_dirty_list_entry *e = &param_dirty_list[i];
        if (e->id == id) {
            e->is_dirty.store(true, std::memory_order_release);
            return;
        }
    }

    BBXPLUG_LOG_WARN(
        "controller::mark_param_dirty: could not find parameter %i. What.", id);
}

void controller::show_host_context_menu(int mouse_x, int mouse_y,
                                        param_id param) {
    BBXPLUG_LOG_WARN("controller::show_host_context_menu: not yet implemented");
}