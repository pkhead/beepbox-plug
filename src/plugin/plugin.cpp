#include "plugin.hpp"

#include <beepbox_synth.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <plugwin/window.hpp>

#ifdef _MSC_VER
#    define strncpy(DEST, SRC, LEN) strcpy_s(DEST, LEN, SRC)
#endif

using namespace bbxplug;

plugin::plugin(const clap_host_t *host) : host(host) {
    set_log_handler(log_handler, this);
}

bool plugin::init() {
    // Fetch host's extensions here
    // Make sure to check that the interface functions are not null pointers
    host_log = (const clap_host_log_t *)host->get_extension(host, CLAP_EXT_LOG);
    host_thread_check = (const clap_host_thread_check_t *)host->get_extension(
        host, CLAP_EXT_THREAD_CHECK);
    host_latency = (const clap_host_latency_t *)host->get_extension(
        host, CLAP_EXT_LATENCY);
    host_state =
        (const clap_host_state_t *)host->get_extension(host, CLAP_EXT_STATE);
    host_params =
        (const clap_host_params_t *)host->get_extension(host, CLAP_EXT_PARAMS);
    host_track_info = (const clap_host_track_info_t *)host->get_extension(
        host, CLAP_EXT_TRACK_INFO);
    host_context_menu = (const clap_host_context_menu_t *)host->get_extension(
        host, CLAP_EXT_CONTEXT_MENU);

#ifdef PLUGIN_TRACK_MEMORY
    bbxs_allocator_s alloc{};
    alloc.alloc = bbxs_mem_alloc;
    alloc.free = bbxs_mem_free;
    alloc.userdata = this;

    bbxs_ctx = bbxs_context_new(&alloc, 0xdeadbeef);
#else
    plug->ctx = bbxs_context_new(NULL, 0xdeadbeef);
#endif

    if (!bbxs_ctx) return false;

    instrument = new audio::instr_device(bbxs_ctx);
    if (!instrument->init(BBXS_SYNTH_CHIP, true)) return false;

    instrument->clap_host = host;
    instrument->clap_host_params = host_params;

    const auto event_cb = [](const audio::device::event_data &ev, void *ud) {
        ::plugin *self = (::plugin *)ud;
        self->on_device_event(ev);
    };
    instrument->set_event_callback(event_cb, this);

    // if (plug->host_track_info) {
    //     plugin_track_info_changed(plug);
    // }

    if (host_log) {
        instrument->set_log_handler(log_handler, this);

        const auto bbx_log = [](bbxs_log_severity_e severity, const char *msg,
                                void *userdata) {
            plugin *plug = (plugin *)userdata;
            clap_log_severity clap_sev = CLAP_LOG_INFO;
            switch (severity) {
            case BBXS_LOG_DEBUG:
                clap_sev = CLAP_LOG_DEBUG;
                break;

            case BBXS_LOG_INFO:
                clap_sev = CLAP_LOG_INFO;
                break;

            case BBXS_LOG_WARNING:
                clap_sev = CLAP_LOG_WARNING;
                break;

            case BBXS_LOG_ERROR:
                clap_sev = CLAP_LOG_ERROR;
                break;

            case BBXS_LOG_FATAL:
                clap_sev = CLAP_LOG_FATAL;
                break;
            }

            plug->host_log->log(plug->host, clap_sev, msg);
        };
        bbxs_set_log_func(bbxs_ctx, bbx_log, this);
    }

    return true;
}

plugin::~plugin() {
    delete instrument;
    bbxs_context_destroy(bbxs_ctx);
}

bool plugin::activate(double sample_rate, uint32_t min_frames_count,
                      uint32_t max_frames_count) {
    return instrument->activate(sample_rate, max_frames_count);
}

void plugin::deactivate() { instrument->deactivate(); }

bool plugin::start_processing() { return instrument->start_processing(); }

void plugin::stop_processing() { instrument->stop_processing(); }

void plugin::reset() {
    // TODO: implement clap reset
}

clap_process_status plugin::process(const clap_process_t *process) {
    if (gui_window) {
        gui::controller &controller = gui_window->controller;
        gui::event_data ev;
        while (controller.dequeue_event(&ev))
            process_gui_event(ev, process);
    }

    return instrument->process(process);
}

void plugin::on_main_thread() { instrument->on_main_thread(); }

void plugin::process_gui_event(const gui::event_data &event,
                               const clap_process_t *process) {
    switch (event.type) {
    case gui::EVENT_TYPE_PARAM_GESTURE_BEGIN: {
        clap_event_param_gesture cev = {
            .header =
                {
                    .size = sizeof(cev),
                    .space_id = CLAP_CORE_EVENT_SPACE_ID,
                    .type = CLAP_EVENT_PARAM_GESTURE_BEGIN,
                },
            .param_id = event.gesture.param_id,
        };
        process->out_events->try_push(process->out_events, &cev.header);
        instrument->process_event(&cev.header, process->out_events);
        break;
    }

    case gui::EVENT_TYPE_PARAM_GESTURE_END: {
        clap_event_param_gesture cev = {
            .header =
                {
                    .size = sizeof(cev),
                    .space_id = CLAP_CORE_EVENT_SPACE_ID,
                    .type = CLAP_EVENT_PARAM_GESTURE_END,
                },
            .param_id = event.gesture.param_id,
        };
        instrument->process_event(&cev.header, process->out_events);
        process->out_events->try_push(process->out_events, &cev.header);
        break;
    }

    case gui::EVENT_TYPE_PARAM_CHANGE: {
        param_id id = event.param_value.param_id;
        double value = event.param_value.value;

        clap_event_param_value cev = {
            .header =
                {
                    .size = sizeof(cev),
                    .space_id = CLAP_CORE_EVENT_SPACE_ID,
                    .type = CLAP_EVENT_PARAM_VALUE,
                },
            .param_id = (clap_id)id,

            .note_id = -1,
            .port_index = -1,
            .channel = -1,
            .key = -1,

            .value = value,
        };
        instrument->process_event(&cev.header, process->out_events);
        process->out_events->try_push(process->out_events, &cev.header);
        break;
    }

    case gui::EVENT_TYPE_ADD_ENVELOPE:
        bbxs_synth_add_envelope((bbxs_synth_s *)instrument->get_bbxs_object());
        break;

    case gui::EVENT_TYPE_REMOVE_ENVELOPE:
        bbxs_synth_remove_envelope(
            (bbxs_synth_s *)instrument->get_bbxs_object(),
            event.envelope_removal.index);
        break;

    case gui::EVENT_TYPE_UPDATE_ENVELOPE: {
        bbxs_envelope_s *env = bbxs_synth_get_envelope(
            (bbxs_synth_s *)instrument->get_bbxs_object(),
            (uint8_t)event.update_envelope.index);
        *env = event.update_envelope.envelope;
        break;
    }

    case gui::EVENT_TYPE_UPDATE_EXSTATE: {
        gui::event_exstate_payload *payload = event.exstate;
        bbxs_synth_s *synth = (bbxs_synth_s *)instrument->get_bbxs_object();
        bbxs_synth_set_exstate(synth, payload->data);
        event.exstate->is_free.store(true, std::memory_order_relaxed);
        break;
    }

    default:
        break;
    }
}

void plugin::on_device_event(const audio::device::event_data &ev) {
    if (!gui_window) return;
    gui::controller &control = gui_window->controller;

    switch (ev.type) {
    [[likely]] case audio::device::EVENT_TYPE_PARAM_CHANGE:
        control.mark_param_dirty(ev.param_id);
        break;
    case audio::device::EVENT_TYPE_RESTART:
        control.request_resync();
        break;
    case audio::device::EVENT_TYPE_TEMPO_CHANGE:
        control.set_song_tempo(ev.new_tempo);
        break;
    }
}

void plugin::log_handler(clap_log_severity sev, const char *msg, void *ud) {
    ::plugin *self = (::plugin *)ud;
    if (self->host_log) self->host_log->log(self->host, sev, msg);
};

//------------------------------------------------------------------------------
// audio ports
//------------------------------------------------------------------------------
uint32_t plugin::audio_ports_count(bool is_input) {
    // no inputs, 1 output
    if (is_input) return 0;
    return 1;
}

bool plugin::audio_ports_get(uint32_t index, bool is_input,
                             clap_audio_port_info_t *info) {
    if (is_input || index > 0) return false;

    info->id = 0;
    std::snprintf(info->name, sizeof(info->name), "%s", "Audio Output");
    info->channel_count = 2;
    info->flags = CLAP_AUDIO_PORT_IS_MAIN;
    info->port_type = CLAP_PORT_STEREO;
    info->in_place_pair = CLAP_INVALID_ID;
    return true;
}

//------------------------------------------------------------------------------
// note ports
//------------------------------------------------------------------------------
uint32_t plugin::note_ports_count(bool is_input) {
    if (!is_input) return 0;
    return 1;
}

bool plugin::note_ports_get(uint32_t index, bool is_input,
                            clap_note_port_info_t *info) {
    if (!is_input || index > 0) return false;

    info->id = 0;
    std::snprintf(info->name, sizeof(info->name), "%s", "Note port");

    info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
    info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
    return true;
}

//------------------------------------------------------------------------------
// latency
//------------------------------------------------------------------------------
uint32_t plugin::latency_get() { return 0; }

//------------------------------------------------------------------------------
// state
//------------------------------------------------------------------------------
bool plugin::state_save(const clap_ostream_t *stream) {
    return instrument->save_state(stream);
}

bool plugin::state_load(const clap_istream_t *stream) {
    return instrument->load_state(stream);
}

//------------------------------------------------------------------------------
// params
//------------------------------------------------------------------------------

uint32_t plugin::params_count() { return instrument->param_count(); }

bool plugin::params_get_info(uint32_t param_index,
                             clap_param_info_t *clap_param_info) {
    param_id pid = instrument->get_param_id(param_index);
    if (pid == INVALID_PARAMETER_ID) return false;

    param_info info = instrument->get_param_info(pid);
    clap_param_info->id = (clap_id)pid;

    if (!info.active) {
        clap_param_info->cookie = NULL;
        strncpy(clap_param_info->name, "-", 256);
        strncpy(clap_param_info->module, "", 1024);
        clap_param_info->default_value = 0.0;
        clap_param_info->min_value = 0.0;
        clap_param_info->max_value = 1.0;
        clap_param_info->flags = CLAP_PARAM_IS_HIDDEN;
        return true;
    }

    const bbxs_param_info_s *bbxs_info = info.info;

    const char *module_name = "";
    if (bbxs_info->group) {
        module_name = bbxs_info->group;
    }

    clap_param_info->cookie = info.cookie;
    strncpy(clap_param_info->name, bbxs_info->name, 256);
    strncpy(clap_param_info->module, module_name, 1024);
    clap_param_info->default_value = bbxs_info->default_value;
    clap_param_info->min_value = bbxs_info->min_value;
    clap_param_info->max_value = bbxs_info->max_value;

    clap_param_info->flags = CLAP_PARAM_IS_AUTOMATABLE;
    if (bbxs_info->type == BBXS_PARAM_UINT8 ||
        bbxs_info->type == BBXS_PARAM_INT) {
        clap_param_info->flags |= CLAP_PARAM_IS_STEPPED;

        if (bbxs_info->enum_values)
            clap_param_info->flags |= CLAP_PARAM_IS_ENUM;
    }

    // ignore this property i suppose ...
    // if (!info->no_modulation)
    //    param_info->flags |= CLAP_PARAM_IS_AUTOMATABLE;

    return true;
}

bool plugin::params_get_value(clap_id id, double *out_value) {
    return instrument->get_param((param_id)id, out_value, nullptr);
}

bool plugin::params_value_to_text(clap_id param_id, double value,
                                  char *out_buffer,
                                  uint32_t out_buffer_capacity) {
    param_info pdata = instrument->get_param_info(param_id);
    const bbxs_param_info_s *info = pdata.info;
    if (!info) return false;

    switch (info->type) {
    case BBXS_PARAM_UINT8:
    case BBXS_PARAM_INT: {
        if (info->enum_values) {
            snprintf(out_buffer, out_buffer_capacity, "%s",
                     info->enum_values[(int)value]);
        } else {
            snprintf(out_buffer, out_buffer_capacity, "%i", (int)value);
        }

        break;
    }

    case BBXS_PARAM_DOUBLE: {
        snprintf(out_buffer, out_buffer_capacity, "%.1f", value);
        break;
    }

    default:
        return false;
    }

    return true;
}

bool plugin::params_text_to_value(clap_id param_id,
                                  const char *param_value_text,
                                  double *out_value) {
    param_info pdata = instrument->get_param_info(param_id);
    const bbxs_param_info_s *info = pdata.info;
    if (!info) return false;

    switch (info->type) {
    case BBXS_PARAM_UINT8:
    case BBXS_PARAM_INT:
        if (info->enum_values) {
            int end_value = (int)info->max_value;
            for (int i = (int)info->min_value; i <= end_value; ++i) {
                if (!strcmp(param_value_text, info->enum_values[i])) {
                    *out_value = (double)i;
                    return true;
                }
            }

            *out_value = 0.0;
            return false;
        } else {
            *out_value = (double)atoi(param_value_text);
        }

        break;

    case BBXS_PARAM_DOUBLE: {
        *out_value = atof(param_value_text);
        break;
    }

    default:
        return false;
    }

    return true;
}

void plugin::params_flush(const clap_input_events_t *in,
                          const clap_output_events_t *out) {
    instrument->flush_params(in, out);
}

//------------------------------------------------------------------------------
// context menu
//------------------------------------------------------------------------------
bool plugin::context_menu_populate(const clap_context_menu_target_t *target,
                                   const clap_context_menu_builder_t *builder) {
    return true;
}

bool plugin::context_menu_perform(const clap_context_menu_target_t *target,
                                  clap_id action_id) {
    return true;
}

//------------------------------------------------------------------------------
// track info
//------------------------------------------------------------------------------
void plugin::track_info_changed() {}

//------------------------------------------------------------------------------
// gui
//------------------------------------------------------------------------------
bool plugin::gui_is_api_supported(const char *api, bool is_floating) {
#ifdef PLUGWIN_API_WIN32
    return !strcmp(api, CLAP_WINDOW_API_WIN32);
#elif defined(PLUGWIN_API_COCOA)
    return !strcmp(api, CLAP_WINDOW_API_COCOA);
#elif defined(PLUGWIN_API_X11)
    return !strcmp(api, CLAP_WINDOW_API_X11);
#else
#    error "No graphics API chosen"
#endif
}

bool plugin::gui_get_preferred_api(const char **api, bool *is_floating) {
#ifdef PLUGWIN_API_WIN32
    *api = CLAP_WINDOW_API_WIN32;
#elif defined(PLUGWIN_API_COCOA)
    *api = CLAP_WINDOW_API_COCOA;
#elif defined(PLUGWIN_API_X11)
    *api = CLAP_WINDOW_API_X11;
#else
#    error "No graphics API chosen"
#endif

    *is_floating = false;
    return true;
}

bool plugin::gui_create(const char *api, bool is_floating) {
    gui_window = new (std::nothrow)
        gui::window(&clap_plugin, host, instrument, bbxs_ctx);
    if (!gui_window) return false;

    if (host_log) {
        gui_window->controller.set_log_handler(log_handler, this);
        gui_window->interface->set_log_handler(log_handler, this);
    }

    return true;
}

void plugin::gui_destroy() {
    delete gui_window;
    gui_window = nullptr;
}

bool plugin::gui_set_scale(double scale) { return false; }

bool plugin::gui_get_size(uint32_t *width, uint32_t *height) {
    if (!gui_window) return false;
    *width = (uint32_t)gui_window->get_width();
    *height = (uint32_t)gui_window->get_height();
    return true;
}

bool plugin::gui_can_resize() { return false; }

bool plugin::gui_get_resize_hints(clap_gui_resize_hints_t *hints) {
    hints->can_resize_horizontally = false;
    hints->can_resize_vertically = false;
    hints->aspect_ratio_width = 2;
    hints->aspect_ratio_height = 3;
    hints->preserve_aspect_ratio = true;
    return true;
}

bool plugin::gui_adjust_size(uint32_t *width, uint32_t *height) {
    return false;
}

bool plugin::gui_set_size(uint32_t width, uint32_t height) { return false; }

bool plugin::gui_set_parent(const clap_window_t *window) {
    if (!gui_window) return false;

    void *handle;
#ifdef PLUGWIN_API_WIN32
    assert(!strcmp(window->api, CLAP_WINDOW_API_WIN32));
    handle = (void *)window->win32;
#elif defined(PLUGWIN_API_COCOA)
    assert(!strcmp(window->api, CLAP_WINDOW_API_COCOA));
    handle = (void *)window->cocoa;
#elif defined(PLUGWIN_API_X11)
    assert(!strcmp(window->api, CLAP_WINDOW_API_X11));
    handle = (void *)window->x11;
#else
#    error "No graphics API chosen"
#endif

    gui_window->set_parent(handle);
    return true;
}

bool plugin::gui_set_transient(const clap_window_t *window) {
    if (!gui_window) return false;

    void *handle;
#ifdef PLUGWIN_API_WIN32
    assert(!strcmp(window->api, CLAP_WINDOW_API_WIN32));
    handle = (void *)window->win32;
#elif defined(PLUGWIN_API_COCOA)
    assert(!strcmp(window->api, CLAP_WINDOW_API_COCOA));
    handle = (void *)window->cocoa;
#elif defined(PLUGWIN_API_X11)
    assert(!strcmp(window->api, CLAP_WINDOW_API_X11));
    handle = (void *)window->x11;
#else
#    error "No graphics API chosen"
#endif

    gui_window->set_transient_parent(handle);
    return true;
}

void plugin::gui_suggest_title(const char *title) {
    if (!gui_window) return;
    gui_window->set_title(title);
}

bool plugin::gui_show() {
    if (!gui_window) return false;
    gui_window->set_visible(true);
    return true;
}

bool plugin::gui_hide() {
    if (!gui_window) return false;
    gui_window->set_visible(false);
    return true;
}

//------------------------------------------------------------------------------

#ifdef PLUGIN_TRACK_MEMORY
void *plugin::bbxs_mem_alloc(size_t size, void *userdata) {
    plugin *self = (plugin *)userdata;
    alloc_struct *alloc =
        (alloc_struct *)std::malloc(sizeof(alloc_struct) + size);
    if (!alloc) return NULL;

    self->mem_allocated += size;
    alloc->size = size;
    return (void *)alloc->data;
}

void plugin::bbxs_mem_free(void *ptr, void *userdata) {
    plugin *self = (plugin *)userdata;
    if (!ptr) return;

    alloc_struct *alloc =
        (alloc_struct *)((uint8_t *)ptr - offsetof(alloc_struct, data));
    self->mem_allocated -= alloc->size;
    std::free(alloc);
}
#endif