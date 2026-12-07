#include "instr_device.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <new>

#include "../system.hpp"

using namespace bbxplug;
using namespace bbxplug::audio;

// must be in same order as the MODULE_* enums for effects
static const bbxs_effect_type_e EFFECTS[] = {
    BBXS_EFFECT_PANNING, BBXS_EFFECT_DISTORTION, BBXS_EFFECT_BITCRUSHER,
    BBXS_EFFECT_CHORUS,  BBXS_EFFECT_ECHO,       BBXS_EFFECT_REVERB,
    BBXS_EFFECT_EQ,      BBXS_EFFECT_VOLUME,
};

instr_device::instr_device(bbxs_context_s *ctx) : bbxs_ctx(ctx) {}

bool instr_device::init(bbxs_synth_type_e p_type, bool enable_switching) {
    type = p_type;

    // calculate type index. type index uses different values than the values
    // for the type enums.
    int type_idx = -1;
    for (int i = 0; i < BBXS_SYNTH_COUNT; ++i) {
        if (synth_type_values[i] == type) {
            type_idx = i;
            break;
        }
    }

    // could not calculate type index for whatever reason, so signal error.
    // (probably that the type is unimplemented, but this case should be
    // impossible in v1.0.0 and later)
    assert(type_idx != -1);
    if (type_idx == -1) {
        return false;
    }

    assert(type_idx >= 0 && type_idx <= UINT8_MAX);

    this->type_index = (uint8_t)type_idx;
    this->new_type_index = (uint8_t)type_idx;

    synth = bbxs_synth_new(bbxs_ctx, type);
    if (!synth) return false;

    for (int i = 0; i < sizeof(EFFECTS) / sizeof(*EFFECTS); ++i) {
        effect_modules[i] = bbxs_effect_new(bbxs_ctx, EFFECTS[i]);
        if (!effect_modules[i]) return false;
    }

    init_params();

    // initialize custom vibrato parameters
    double vibrato_preset;
    if (get_param(BBXPLUG_GSYNPARAM(VIBRATO_PRESET), &vibrato_preset, nullptr))
        apply_vibrato_preset((bbxs_vibrato_preset_e)vibrato_preset);

    return true;
}

instr_device::~instr_device() {
    // caller should have called this before, but do it again just in case.
    deactivate();

    bbxs_synth_destroy(synth);
    for (int i = 0; i < MODULE_EFFECT_COUNT; i++) {
        bbxs_effect_destroy(effect_modules[i]);
    }
}

device::type instr_device::get_type() const { return device::TYPE_SYNTH; }

void *instr_device::get_bbxs_object() const { return synth; }

bool instr_device::activate(double sample_rate, uint32_t max_frames_count) {
    assert(clap_host);
    assert(clap_host_params);

    if (load_new_state_on_restart) {
        load_new_state_on_restart = false;
        load_new_state_on_process.store(false, std::memory_order_seq_cst);
        apply_state(new_state_load);
        free_state_load_allocations();
    } else if (!commit_type_switch(true))
        return false;

    this->sample_rate = sample_rate;
    bbxs_synth_set_sample_rate(synth, sample_rate);

    for (int i = 0; i < MODULE_EFFECT_COUNT; ++i) {
        if (effect_modules[i])
            bbxs_effect_set_sample_rate(effect_modules[i], sample_rate);
    }

    // allocate process blocks
    delete synth_mono_buffer;
    synth_mono_buffer = new (std::nothrow) float[max_frames_count];
    if (!synth_mono_buffer) return false;

    delete process_block_alloc;
    process_block_alloc = new (std::nothrow) float[max_frames_count * 2];
    if (!process_block_alloc) return false;

    for (int i = 0; i < 2; ++i) {
        process_block[i] = process_block_alloc + max_frames_count * i;
    }

    is_active = true;
    return true;
}

void instr_device::deactivate() {
    is_active = false;

    delete process_block_alloc;
    process_block_alloc = nullptr;
    process_block[0] = nullptr;
    process_block[1] = nullptr;

    delete synth_mono_buffer;
    synth_mono_buffer = nullptr;
}

bool instr_device::start_processing() {
    is_processing.store(true, std::memory_order_relaxed);
    return true;
}

void instr_device::stop_processing() {
    is_processing.store(false, std::memory_order_relaxed);
}

void instr_device::on_main_thread() { free_state_load_allocations(); }

uint32_t instr_device::param_count() { return (uint32_t)param_id_list.size(); }

param_id instr_device::get_param_id(uint32_t index) const {
    if (index >= param_id_list.size()) return INVALID_PARAMETER_ID;
    return param_id_list[index];
}

param_info instr_device::get_param_info(param_id id) const {
    const param_data *data;
    {
        const auto &it = param_database.find(id);
        assert(it != param_database.end());
        if (it == param_database.end()) return {};
        data = &it->second;
    }

    param_info ret;
    ret.active = !data->inactive;
    ret.cookie = (void *)&data->cookie;
    ret.info = data->info;
    return ret;
}

bool instr_device::set_param(param_id id, double value, void *p_cookie) {
    const param_cookie *cookie = (const param_cookie *)p_cookie;
    if (!cookie) {
        const auto &it = param_database.find(id);
        if (it == param_database.end()) return false;
        if (it->second.inactive) return false;
        cookie = &it->second.cookie;
    }

    return param_cookie_set(cookie, id, value);
}

bool instr_device::get_param(param_id id, double *value,
                             const void *p_cookie) const {
    const param_cookie *cookie = (const param_cookie *)p_cookie;
    if (!cookie) {
        const auto &it = param_database.find(id);
        if (it == param_database.end()) return false;
        if (it->second.inactive) return false;
        cookie = &it->second.cookie;
    }

    return param_cookie_get(cookie, id, value);
}

void instr_device::handle_param_value_event(
    const clap_event_param_value_t &ev,
    const clap_output_events_t *out_events) {
    switch (ev.param_id) {
    // if the vibrato preset parameter change, also update the custom
    // vibrato parameters according to the new preset.
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_PRESET): {
        // in Bitwig, undo-ing otherwise will cause the parameters to be set
        // incorrectly due to feedback. this fixes it but at the cost of the
        // parameters not being updated when adjusted by the generic GUI. oh
        // well.
        if (!is_vibrato_preset_touched) break;

        double value;
        if (!(get_param(ev.param_id, &value, ev.cookie) && value != ev.value))
            break;

        if ((int)ev.value == BBXS_VIBRATO_PRESET_CUSTOM) break;

        // begin parameter gestures if this parameter was just touched
        if (!sent_vibrato_param_gestures) {
            sent_vibrato_param_gestures = true;
            clap_event_param_gesture_t gesture = {
                .header =
                    {
                        .size = sizeof(gesture),
                        .time = ev.header.time,
                        .space_id = CLAP_CORE_EVENT_SPACE_ID,
                        .type = CLAP_EVENT_PARAM_GESTURE_BEGIN,
                        .flags = ev.header.flags,
                    },
            };

            gesture.param_id = BBXPLUG_GSYNPARAM(VIBRATO_DEPTH);
            out_events->try_push(out_events, &gesture.header);
            gesture.param_id = BBXPLUG_GSYNPARAM(VIBRATO_SPEED);
            out_events->try_push(out_events, &gesture.header);
            gesture.param_id = BBXPLUG_GSYNPARAM(VIBRATO_DELAY);
            out_events->try_push(out_events, &gesture.header);
            gesture.param_id = BBXPLUG_GSYNPARAM(VIBRATO_TYPE);
            out_events->try_push(out_events, &gesture.header);
        }

        // update vibrato parameters
        clap_event_param_value_t update_ev = {
            .header =
                {
                    .size = sizeof(update_ev),
                    .time = ev.header.time,
                    .space_id = CLAP_CORE_EVENT_SPACE_ID,
                    .type = CLAP_EVENT_PARAM_VALUE,
                    .flags = ev.header.flags,
                },
            .note_id = ev.note_id,
            .port_index = ev.port_index,
            .channel = ev.channel,
            .key = ev.key,
        };

        apply_vibrato_preset((bbxs_vibrato_preset_e)ev.value);

#define UPDATE_PARAM(PARAM)                                                    \
    update_ev.param_id = BBXPLUG_GSYNPARAM(PARAM);                             \
    get_param(BBXPLUG_GSYNPARAM(PARAM), &update_ev.value, nullptr);            \
    out_events->try_push(out_events, &update_ev.header);                       \
    dispatch_event(                                                            \
        {.type = EVENT_TYPE_PARAM_CHANGE, .param_id = update_ev.param_id});

        UPDATE_PARAM(VIBRATO_DEPTH)
        UPDATE_PARAM(VIBRATO_SPEED)
        UPDATE_PARAM(VIBRATO_DELAY)
        UPDATE_PARAM(VIBRATO_TYPE)

#undef UPDATE_PARAM
        break;
    }

    // if modifying a custom vibrato parameter, force the "preset" parameter to
    // be set to custom
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_DEPTH):
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_SPEED):
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_DELAY):
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_TYPE):
        if (!is_vibrato_param_touched) break;

        double cur_preset;
        if (!get_param(BBXPLUG_GSYNPARAM(VIBRATO_PRESET), &cur_preset, nullptr))
            break;

        if ((int)cur_preset == BBXS_VIBRATO_PRESET_CUSTOM) break;

        // begin parameter gesture if touch began
        if (!sent_vibrato_preset_gesture) {
            sent_vibrato_preset_gesture = true;

            clap_event_param_gesture_t gesture = {
                .header =
                    {
                        .size = sizeof(gesture),
                        .time = ev.header.time,
                        .space_id = CLAP_CORE_EVENT_SPACE_ID,
                        .type = CLAP_EVENT_PARAM_GESTURE_BEGIN,
                        .flags = ev.header.flags,
                    },
                .param_id = BBXPLUG_GSYNPARAM(VIBRATO_PRESET),
            };
            out_events->try_push(out_events, &gesture.header);
        }

        // update preset parameter
        clap_event_param_value_t update_ev = {
            .header =
                {
                    .size = sizeof(update_ev),
                    .time = ev.header.time,
                    .space_id = CLAP_CORE_EVENT_SPACE_ID,
                    .type = CLAP_EVENT_PARAM_VALUE,
                    .flags = ev.header.flags,
                },
            .param_id = BBXPLUG_GSYNPARAM(VIBRATO_PRESET),
            .note_id = ev.note_id,
            .port_index = ev.port_index,
            .channel = ev.channel,
            .key = ev.key,
            .value = (double)BBXS_VIBRATO_PRESET_CUSTOM,
        };

        set_param(update_ev.param_id, update_ev.value, nullptr);
        out_events->try_push(out_events, &update_ev.header);
        dispatch_event(
            {.type = EVENT_TYPE_PARAM_CHANGE, .param_id = update_ev.param_id});
        break;
    }

    set_param(ev.param_id, ev.value, ev.cookie);
    dispatch_event({.type = EVENT_TYPE_PARAM_CHANGE, .param_id = ev.param_id});
}

void instr_device::handle_gesture_begin(
    const clap_event_param_gesture_t &ev,
    const clap_output_events_t *out_events) {
    switch (ev.param_id) {
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_PRESET):
        is_vibrato_preset_touched = true;
        break;

    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_DEPTH):
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_SPEED):
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_DELAY):
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_TYPE):
        is_vibrato_param_touched = true;
        break;
    }
}

void instr_device::handle_gesture_end(const clap_event_param_gesture_t &ev,
                                      const clap_output_events_t *out_events) {
    switch (ev.param_id) {
    // if the "vibrato type" parameter was let go, dispatch gesture end events
    // for each custom vibrato parameter.
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_PRESET):
        if (sent_vibrato_param_gestures) {
            clap_event_param_gesture_t gesture = {
                .header =
                    {
                        .size = sizeof(gesture),
                        .time = ev.header.time,
                        .space_id = CLAP_CORE_EVENT_SPACE_ID,
                        .type = CLAP_EVENT_PARAM_GESTURE_END,
                        .flags = ev.header.flags,
                    },
            };

            gesture.param_id = BBXPLUG_GSYNPARAM(VIBRATO_DEPTH);
            out_events->try_push(out_events, &gesture.header);
            gesture.param_id = BBXPLUG_GSYNPARAM(VIBRATO_SPEED);
            out_events->try_push(out_events, &gesture.header);
            gesture.param_id = BBXPLUG_GSYNPARAM(VIBRATO_DELAY);
            out_events->try_push(out_events, &gesture.header);
            gesture.param_id = BBXPLUG_GSYNPARAM(VIBRATO_TYPE);
            out_events->try_push(out_events, &gesture.header);
        }

        is_vibrato_preset_touched = false;
        sent_vibrato_param_gestures = false;
        break;

    // if a custom vibrato parameter was let go, dispatch gesture end event for
    // the vibrato preset parameter
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_DEPTH):
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_SPEED):
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_DELAY):
    [[unlikely]] case BBXPLUG_GSYNPARAM(VIBRATO_TYPE):
        if (sent_vibrato_preset_gesture) {
            clap_event_param_gesture_t gesture = {
                .header =
                    {
                        .size = sizeof(gesture),
                        .time = ev.header.time,
                        .space_id = CLAP_CORE_EVENT_SPACE_ID,
                        .type = CLAP_EVENT_PARAM_GESTURE_END,
                        .flags = ev.header.flags,
                    },
                .param_id = BBXPLUG_GSYNPARAM(VIBRATO_PRESET),
            };
            out_events->try_push(out_events, &gesture.header);
        }

        is_vibrato_param_touched = false;
        sent_vibrato_preset_gesture = false;
        break;
    }
}

void instr_device::set_effect_active(bbxs_effect_type_e effect, bool value) {}

bool instr_device::commit_type_switch(bool request_gui_resync) {
    // load new instrument type when requested
    if (new_type_index != type_index && synth) {
        bbxs_synth_type_e new_type = synth_type_values[new_type_index];

        type_index = new_type_index;
        type = new_type;

        bbxs_synth_s *new_synth = bbxs_synth_new(bbxs_ctx, new_type);
        if (!new_synth) return false;

        if (!copy_synth_config(synth, new_synth)) return false;

        bbxs_synth_destroy(synth);
        synth = new_synth;

        init_params();

        if (clap_host_params && clap_host_params->rescan) {
            clap_host_params->rescan(clap_host, CLAP_PARAM_RESCAN_ALL);
        } else {
            BBXPLUG_LOG_WARN("commit_type_switch: host does not support "
                             "parameter rescanning");
        }

        // dispatch restart to gui, which will result in the gui rescanning all
        // the parameters
        if (request_gui_resync) dispatch_event({.type = EVENT_TYPE_RESTART});

        frames_until_next_tick = 0;
    }

    return true;
}

bool instr_device::apply_vibrato_preset(bbxs_vibrato_preset_e preset) {
    if (preset == BBXS_VIBRATO_PRESET_CUSTOM) return true;

    bbxs_vibrato_params_s params;
    bbxs_vibrato_preset_params(preset, &params);

    int fail = 0;
    fail |= !set_param(BBXPLUG_GSYNPARAM(VIBRATO_DEPTH), params.depth, nullptr);
    fail |= !set_param(BBXPLUG_GSYNPARAM(VIBRATO_SPEED), params.speed, nullptr);
    fail |= !set_param(BBXPLUG_GSYNPARAM(VIBRATO_DELAY), params.delay, nullptr);
    fail |= !set_param(BBXPLUG_GSYNPARAM(VIBRATO_TYPE), params.type, nullptr);
    return fail != 0;
}

//------------------------------------------------------------------------------
// parameter setup
//------------------------------------------------------------------------------

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#ifndef BBXS_FM6_PARAM_COUNT
#    define BBXS_FM6_PARAM_COUNT 0 // in case I forget to add this type later on
#endif

static constexpr int MAX_SYNTH_PARAM_COUNT =
    BBXS_BASE_PARAM_COUNT +
    MAX(BBXS_CHIP_PARAM_COUNT,
        MAX(BBXS_FM_PARAM_COUNT,
            MAX(BBXS_NOISE_PARAM_COUNT,
                MAX(BBXS_PULSE_WIDTH_PARAM_COUNT,
                    MAX(BBXS_CUSTOM_CHIP_PARAM_COUNT,
                        MAX(BBXS_HARMONICS_PARAM_COUNT,
                            MAX(BBXS_SPECTRUM_PARAM_COUNT,
                                MAX(BBXS_PICKED_STRING_PARAM_COUNT,
                                    MAX(BBXS_FM6_PARAM_COUNT,
                                        BBXS_SUPERSAW_PARAM_COUNT)))))))));

void instr_device::init_params() {
    param_id_list.clear();
    param_database.clear();

#define PARAM(ID, INFO, ...)                                                   \
    do {                                                                       \
        param_database[ID] = {false, INFO, __VA_ARGS__};                       \
        param_id_list.push_back(ID);                                           \
    } while (false);
#define CTL(...) BBXPLUG_CTLPARAM(__VA_ARGS__)
#define SYN(...) BBXPLUG_SYNPARAM(__VA_ARGS__)
#define CTL_INFO(MODULE, MODULE_LOWER, NAME)                                   \
    &MODULE_LOWER##_control_param_info[MODULE##_CONTROL_PARAM_##NAME]
#define CTL_PARAM(MODULE, MODULE_LOWER, NAME, ...)                             \
    PARAM(CTL(MODULE, NAME), CTL_INFO(MODULE, MODULE_LOWER, NAME),             \
          ##__VA_ARGS__)

    // clang-format off
    // control params
    CTL_PARAM(SYNTH, synth, TYPE, {
        param_cookie::TYPE_FUNC,
        this,

        // set
        [](param_id id, double value, void *ud) {
            instr_device *self = (instr_device *)ud;
            self->new_type_index = (int)value;

            if (self->new_type_index != self->type_index) {
                // -1 means that instrument type is not implemented yet
                if (synth_type_values[self->new_type_index] == -1) {
                    self->new_type_index = self->type_index;
                } else if (self->clap_host->request_restart) {
                    self->clap_host->request_restart(self->clap_host);
                }
            }

            return true;
        },

        // get
        [](param_id id, double *value, void *ud) {
            instr_device *self = (instr_device *)ud;
            *value = (double)self->type_index;
            return true;
        }
    });
    CTL_PARAM(GENERAL, general, GAIN, {
        param_cookie::TYPE_FLOAT64,
        &gain,
    });
    CTL_PARAM(SONG_INFO, song_info, USE_SONG_TEMPO, {
        param_cookie::TYPE_BOOL,
        &use_song_tempo,
    });
    CTL_PARAM(SONG_INFO, song_info, TEMPO, {
        param_cookie::TYPE_FLOAT64,
        &custom_tempo,
    });
    CTL_PARAM(SONG_INFO, song_info, MULTIPLIER, {
        param_cookie::TYPE_FLOAT64,
        &tempo_multiplier,
    });
    CTL_PARAM(SONG_INFO, song_info, BASE_KEY, {
        param_cookie::TYPE_INT,
        &song_base_key,
    });
    // clang-format on

    // synth parameters
    int synth_param_count = (int)bbxs_synth_param_count(type);
    auto register_synth_param = [&](int i) {
        const bbxs_param_info_s *info = bbxs_synth_param_info(type, i);
        assert(info);
        if (!info) return;

        switch (info->type) {
        case BBXS_PARAM_DOUBLE:
            PARAM(param_global_id(MODULE_SYNTH, i), info,
                  {param_cookie::TYPE_BBXS_SYNTH_PARAM_DOUBLE, synth});
            break;

        case BBXS_PARAM_INT:
        case BBXS_PARAM_UINT8:
            PARAM(param_global_id(MODULE_SYNTH, i), info,
                  {param_cookie::TYPE_BBXS_SYNTH_PARAM_INT, synth});
            break;
        }
    };

    auto register_effect_param = [&](param_module module, int index) -> bool {
        int efi = module - MODULE_FIRST_EFFECT;

        bbxs_effect_s *effect = effect_modules[efi];
        assert(effect);
        if (!effect) return false;

        bbxs_effect_type_e effect_type = bbxs_effect_type(effect);
        const bbxs_param_info_s *info =
            bbxs_effect_param_info(effect_type, index);
        assert(info);
        if (!info) return false;

        switch (info->type) {
        case BBXS_PARAM_DOUBLE:
            PARAM(param_global_id(module, index), info,
                  {param_cookie::TYPE_BBXS_EFFECT_PARAM_DOUBLE, effect});
            break;

        case BBXS_PARAM_INT:
        case BBXS_PARAM_UINT8:
            PARAM(param_global_id(module, index), info,
                  {param_cookie::TYPE_BBXS_EFFECT_PARAM_INT, effect});
            break;
        }

        return true;
    };

    // everything from the "General" category, neatly ordered
    register_effect_param(MODULE_VOLUME, BBXS_VOLUME_PARAM_VOLUME);
    register_synth_param(BBXS_PARAM_FADE_IN);
    register_synth_param(BBXS_PARAM_FADE_OUT);
    register_effect_param(MODULE_PANNING, BBXS_PANNING_PARAM_PAN);
    register_effect_param(MODULE_PANNING, BBXS_PANNING_PARAM_PAN_DELAY);

    // modulation targets
    register_synth_param(BBXS_PARAM_MOD_X);
    register_synth_param(BBXS_PARAM_MOD_Y);

    // synth type-specific parameters
    for (int i = BBXS_BASE_PARAM_COUNT; i < synth_param_count; i++)
        register_synth_param(i);

    // filler
    for (int i = synth_param_count; i < MAX_SYNTH_PARAM_COUNT; i++) {
        param_id id = param_global_id(MODULE_SYNTH, i);
        param_database[id] = {true, &unused_param_info};
        param_id_list.push_back(id);
    }

    // note effects
    for (int i = 0; i < synth_param_count; i++) {
        const bbxs_param_info_s *info = bbxs_synth_param_info(type, i);
        assert(info);
        if (!info || !info->group) return;

        const char *group = info->group;
        size_t slen = strlen(group);
        if (slen == 7 && !strcmp(group, "Effects") ||
            slen > 7 && !memcmp(group, "Effects/", 8)) {
            register_synth_param(i);
        }
    }

    // all the audio effects
    for (int efi = 0; efi < MODULE_EFFECT_COUNT; efi++) {
        bbxs_effect_s *effect = effect_modules[efi];
        assert(effect);
        if (!effect) continue;

        param_module module_index = (param_module)(MODULE_FIRST_EFFECT + efi);

        // these modules were already accounted for
        if (module_index == MODULE_PANNING || module_index == MODULE_VOLUME)
            continue;

            // add associated effect enable control param if it exists
#define HANDLE_CONTROL_PARAM(NAME)                                             \
    case MODULE_##NAME:                                                        \
        PARAM(CTL(EFFECT, ENABLE_##NAME),                                      \
              &effect_control_param_info[BBXPLUG_EFFECT_CONTROL_IDX(NAME)],    \
              {param_cookie::TYPE_BOOL,                                        \
               &enabled_effects[BBXPLUG_EFFECT_CONTROL_IDX(NAME)]});           \
        break

        switch (module_index) {
            HANDLE_CONTROL_PARAM(DISTORTION);
            HANDLE_CONTROL_PARAM(BITCRUSHER);
            HANDLE_CONTROL_PARAM(CHORUS);
            HANDLE_CONTROL_PARAM(ECHO);
            HANDLE_CONTROL_PARAM(REVERB);
        default:
            break;
        }
#undef HANDLE_CONTROL_PARAM

        // add all parameters of the effect
        bbxs_effect_type_e effect_type = bbxs_effect_type(effect);
        int effect_param_count = (int)bbxs_effect_param_count(effect_type);
        for (int i = 0; i < effect_param_count; i++) {
            register_effect_param(module_index, i);
        }
    }

#undef PARAM
#undef CTL
#undef SYN
#undef CTL_PARAM
}

bool instr_device::param_cookie_set(const param_cookie *cookie, param_id id,
                                    double value) {
    param_id local_index;

    switch (cookie->type) {
    case param_cookie::TYPE_FLOAT64:
        *((double *)cookie->userdata) = value;
        return true;

    case param_cookie::TYPE_INT:
        *((int *)cookie->userdata) = (int)value;
        return true;

    case param_cookie::TYPE_BOOL:
        *((bool *)cookie->userdata) = value >= 0.5;
        return true;

    case param_cookie::TYPE_FUNC:
        return cookie->set(id, value, cookie->userdata);

    case param_cookie::TYPE_BBXS_SYNTH_PARAM_DOUBLE:
        local_index = id & PARAM_LOCAL_INDEX_MASK;
        return !bbxs_synth_set_param_double((bbxs_synth_s *)cookie->userdata,
                                            (uint32_t)local_index, value);

    case param_cookie::TYPE_BBXS_SYNTH_PARAM_INT:
        local_index = id & PARAM_LOCAL_INDEX_MASK;
        return !bbxs_synth_set_param_int((bbxs_synth_s *)cookie->userdata,
                                         (uint32_t)local_index, (int)value);

    case param_cookie::TYPE_BBXS_EFFECT_PARAM_DOUBLE:
        local_index = id & PARAM_LOCAL_INDEX_MASK;
        return !bbxs_effect_set_param_double((bbxs_effect_s *)cookie->userdata,
                                             (uint32_t)local_index, value);

    case param_cookie::TYPE_BBXS_EFFECT_PARAM_INT:
        local_index = id & PARAM_LOCAL_INDEX_MASK;
        return !bbxs_effect_set_param_int((bbxs_effect_s *)cookie->userdata,
                                          (uint32_t)local_index, (int)value);
    }

    assert(0);
    return false;
}

bool instr_device::param_cookie_get(const param_cookie *cookie, param_id id,
                                    double *value) {
    param_id local_index;
    bool s;
    int ivalue;

    switch (cookie->type) {
    case param_cookie::TYPE_FLOAT64:
        *value = *((double *)cookie->userdata);
        return true;

    case param_cookie::TYPE_INT:
        *value = (double)*((int *)cookie->userdata);
        return true;

    case param_cookie::TYPE_BOOL:
        *value = *((bool *)cookie->userdata) ? 1.0 : 0.0;
        return true;

    case param_cookie::TYPE_FUNC:
        return cookie->get(id, value, cookie->userdata);

    case param_cookie::TYPE_BBXS_SYNTH_PARAM_DOUBLE:
        local_index = id & PARAM_LOCAL_INDEX_MASK;
        return !bbxs_synth_get_param_double((bbxs_synth_s *)cookie->userdata,
                                            (uint32_t)local_index, value);

    case param_cookie::TYPE_BBXS_SYNTH_PARAM_INT:
        local_index = id & PARAM_LOCAL_INDEX_MASK;
        s = !bbxs_synth_get_param_int((bbxs_synth_s *)cookie->userdata,
                                      (uint32_t)local_index, &ivalue);
        if (!s) return false;
        *value = (double)ivalue;
        return true;

    case param_cookie::TYPE_BBXS_EFFECT_PARAM_DOUBLE:
        local_index = id & PARAM_LOCAL_INDEX_MASK;
        return !bbxs_effect_get_param_double((bbxs_effect_s *)cookie->userdata,
                                             (uint32_t)local_index, value);

    case param_cookie::TYPE_BBXS_EFFECT_PARAM_INT:
        local_index = id & PARAM_LOCAL_INDEX_MASK;
        s = !bbxs_effect_get_param_int((bbxs_effect_s *)cookie->userdata,
                                       (uint32_t)local_index, &ivalue);
        if (!s) return false;
        *value = (double)ivalue;
        return true;
    }

    assert(0);
    return false;
}

int instr_device::send_param(param_id id, const clap_output_events_t *out) {
    double value;
    if (!get_param(id, &value, nullptr)) return 1;

    clap_event_param_value_t ev = {
        .header =
            {
                .size = sizeof(ev),
                .space_id = CLAP_CORE_EVENT_SPACE_ID,
                .type = CLAP_EVENT_PARAM_VALUE,
            },
        .param_id = id,
        .cookie = nullptr,

        .note_id = -1,
        .port_index = -1,
        .channel = -1,
        .key = -1,

        .value = value,
    };

    if (!out->try_push(out, &ev.header)) return 2;

    return 0;
}

//------------------------------------------------------------------------------
// copy_synth_config
//------------------------------------------------------------------------------

static bool get_synth_unison(const bbxs_synth_s *syn, int *value) {
    bool s;
    switch (bbxs_synth_type(syn)) {
    case BBXS_SYNTH_CHIP:
        if (!value) return true;
        s = bbxs_synth_get_param_int(syn, BBXS_CHIP_PARAM_UNISON, value);
        break;
    case BBXS_SYNTH_CUSTOM_CHIP:
        if (!value) return true;
        s = bbxs_synth_get_param_int(syn, BBXS_CUSTOM_CHIP_PARAM_UNISON, value);
        break;
    case BBXS_SYNTH_HARMONICS:
        if (!value) return true;
        s = bbxs_synth_get_param_int(syn, BBXS_HARMONICS_PARAM_UNISON, value);
        break;
    case BBXS_SYNTH_PICKED_STRING:
        if (!value) return true;
        s = bbxs_synth_get_param_int(syn, BBXS_PICKED_STRING_PARAM_UNISON,
                                     value);
        break;
    case BBXS_SYNTH_NOISE:
        if (!value) return true;
        s = bbxs_synth_get_param_int(syn, BBXS_NOISE_PARAM_UNISON, value);
        break;

    default:
        return false;
    }

    return s == 0;
}

static bool set_synth_unison(bbxs_synth_s *syn, int value) {
    bool s;
    switch (bbxs_synth_type(syn)) {
    case BBXS_SYNTH_CHIP:
        s = bbxs_synth_set_param_int(syn, BBXS_CHIP_PARAM_UNISON, value);
        break;
    case BBXS_SYNTH_CUSTOM_CHIP:
        s = bbxs_synth_set_param_int(syn, BBXS_CUSTOM_CHIP_PARAM_UNISON, value);
        break;
    case BBXS_SYNTH_HARMONICS:
        s = bbxs_synth_set_param_int(syn, BBXS_HARMONICS_PARAM_UNISON, value);
        break;
    case BBXS_SYNTH_PICKED_STRING:
        s = bbxs_synth_set_param_int(syn, BBXS_PICKED_STRING_PARAM_UNISON,
                                     value);
        break;
    case BBXS_SYNTH_NOISE:
        s = bbxs_synth_set_param_int(syn, BBXS_NOISE_PARAM_UNISON, value);
        break;

    default:
        return false;
    }

    return s == 0;
}

bool instr_device::copy_synth_config(const bbxs_synth_s *src,
                                     bbxs_synth_s *dst) {
    bbxs_synth_type_e src_type = bbxs_synth_type(src);
    bbxs_synth_type_e dst_type = bbxs_synth_type(dst);

    // copy base parameters
    for (uint32_t i = 0; i < BBXS_BASE_PARAM_COUNT; ++i) {
        double v;
        if (bbxs_synth_get_param_double(src, i, &v)) return false;

        if (bbxs_synth_set_param_double(dst, i, v)) return false;
    }

    // retain unison parameter
    int src_unison;
    if (get_synth_unison(src, &src_unison) && get_synth_unison(dst, NULL))
        set_synth_unison(dst, src_unison);

    // retain harmonics data between harmonic and picked string instrument types
    if ((src_type == BBXS_SYNTH_HARMONICS &&
         dst_type == BBXS_SYNTH_PICKED_STRING)) {
        for (int i = 0; i < BBXS_HARMONICS_CONTROL_COUNT; ++i) {
            int v;
            int s = bbxs_synth_get_param_int(
                src, BBXS_HARMONICS_PARAM_CONTROL_FIRST + i, &v);

            assert(s == 0);
            if (s != 0) return false;

            s = bbxs_synth_set_param_int(
                dst, BBXS_PICKED_STRING_PARAM_CONTROL_FIRST + i, v);

            assert(s == 0);
            if (s != 0) return false;
        }
    } else if ((src_type == BBXS_SYNTH_PICKED_STRING &&
                dst_type == BBXS_SYNTH_HARMONICS)) {
        for (int i = 0; i < BBXS_HARMONICS_CONTROL_COUNT; ++i) {
            int v;
            int s = bbxs_synth_get_param_int(
                src, BBXS_PICKED_STRING_PARAM_CONTROL_FIRST + i, &v);

            assert(s == 0);
            if (s != 0) return false;

            s = bbxs_synth_set_param_int(
                dst, BBXS_HARMONICS_PARAM_CONTROL_FIRST + i, v);

            assert(s == 0);
            if (s != 0) return false;
        }
    }

    // copy compatible envelope data
    const bbxs_envelope_s *src_envelopes =
        bbxs_synth_get_envelope((bbxs_synth_s *)src, 0);

    // get both src and dst envelope targets. voice effect targets are
    // not included in the list, so i need to determine if it's a generator
    // envelope target by seeing if it's in the source target list.
    size_t src_env_target_count;
    const bbxs_envelope_compute_index_e *src_env_targets =
        bbxs_synth_envelope_targets(src_type, &src_env_target_count);

    size_t dst_env_target_count;
    const bbxs_envelope_compute_index_e *dst_env_targets =
        bbxs_synth_envelope_targets(dst_type, &dst_env_target_count);

    for (uint8_t i = 0; i < bbxs_synth_envelope_count(src); ++i) {
        const bbxs_envelope_s *src_envelope = src_envelopes + i;
        bbxs_envelope_s *dst_envelope = bbxs_synth_add_envelope(dst);
        *dst_envelope = *src_envelope;

        bool is_src_target = false;
        bool is_dst_target = false;

        for (size_t i = 0; i < src_env_target_count; ++i) {
            if (src_env_targets[i] == src_envelope->index) {
                is_src_target = true;
                break;
            }
        }

        for (size_t i = 0; i < dst_env_target_count; ++i) {
            if (dst_env_targets[i] == src_envelope->index) {
                is_dst_target = true;
                break;
            }
        }

        if (is_src_target && !is_dst_target) {
            dst_envelope->index = BBXS_ENV_INDEX_NONE;
        }
    }

    return true;
}