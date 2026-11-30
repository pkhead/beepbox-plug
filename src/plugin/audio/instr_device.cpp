#include "instr_device.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>

#include "../system.hpp"

using namespace bbxplug;

#define EFFECT_MODULE(NAME) (MODULE_##NAME - MODULE_FIRST_EFFECT)
#define EFFECT_CONTROL_IDX(NAME) EFFECT_CONTROL_PARAM_ENABLE_##NAME

static bbxs_synth_type_e synth_type_values[BBXS_SYNTH_COUNT] = {
    BBXS_SYNTH_CHIP,      BBXS_SYNTH_PULSE_WIDTH,   BBXS_SYNTH_SUPERSAW,
    BBXS_SYNTH_HARMONICS, BBXS_SYNTH_PICKED_STRING, BBXS_SYNTH_SPECTRUM,
    BBXS_SYNTH_FM,        BBXS_SYNTH_CUSTOM_CHIP,   BBXS_SYNTH_NOISE};

static constexpr bbxs_effect_type_e EFFECTS[] = {
    BBXS_EFFECT_PANNING, BBXS_EFFECT_DISTORTION, BBXS_EFFECT_BITCRUSHER,
    BBXS_EFFECT_CHORUS,  BBXS_EFFECT_ECHO,       BBXS_EFFECT_REVERB,
    BBXS_EFFECT_EQ,      BBXS_EFFECT_VOLUME,
};

static int get_synth_type_index(bbxs_synth_type_e type);

instr_device::instr_device(bbxs_context_s *ctx) : bbxs_ctx(ctx) {}

bool instr_device::init(bbxs_synth_type_e p_type, bool enable_switching) {
    type = p_type;

    // calculate type index. type index uses different values than the values
    // for the type enums.
    int type_idx = get_synth_type_index(p_type);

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

    // must be in same order as the MODULE_* enums for effects
    static constexpr bbxs_effect_type_e EFFECTS[] = {
        BBXS_EFFECT_PANNING, BBXS_EFFECT_DISTORTION, BBXS_EFFECT_BITCRUSHER,
        BBXS_EFFECT_CHORUS,  BBXS_EFFECT_ECHO,       BBXS_EFFECT_REVERB,
        BBXS_EFFECT_EQ,      BBXS_EFFECT_VOLUME,
    };

    for (int i = 0; i < sizeof(EFFECTS) / sizeof(*EFFECTS); ++i) {
        enabled_effects[i] = false;
        running_effects[i] = false;

        effect_modules[i] = bbxs_effect_new(bbxs_ctx, EFFECTS[i]);
        if (!effect_modules[i]) return false;
    }

    init_params();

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
    } else if (!commit_type_switch())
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

void instr_device::set_effect_active(bbxs_effect_type_e effect, bool value) {}

bool instr_device::commit_type_switch() {
    // load new instrument type when requested
    if (new_type_index != type_index && synth) {
        bbxs_synth_type_e new_type = synth_type_values[new_type_index];
        assert(new_type != -1);
        if (new_type == -1) return false;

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

        frames_until_next_tick = 0;
    }

    return true;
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
    CTL_PARAM(TEMPO, tempo, MULTIPLIER, {
        param_cookie::TYPE_FLOAT64,
        &tempo_multiplier,
    });
    CTL_PARAM(TEMPO, tempo, USE_OVERRIDE, {
        param_cookie::TYPE_BOOL,
        &tempo_use_override,
    });
    CTL_PARAM(TEMPO, tempo, OVERRIDE, {
        param_cookie::TYPE_FLOAT64,
        &tempo_override,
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
              &effect_control_param_info[EFFECT_CONTROL_IDX(NAME)],            \
              {param_cookie::TYPE_BOOL,                                        \
               &enabled_effects[EFFECT_CONTROL_IDX(NAME)]});                   \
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
    int src_env_target_count;
    const bbxs_envelope_compute_index_e *src_env_targets =
        bbxs_synth_envelope_targets(src_type, &src_env_target_count);

    int dst_env_target_count;
    const bbxs_envelope_compute_index_e *dst_env_targets =
        bbxs_synth_envelope_targets(dst_type, &dst_env_target_count);

    for (uint8_t i = 0; i < bbxs_synth_envelope_count(src); ++i) {
        const bbxs_envelope_s *src_envelope = src_envelopes + i;
        bbxs_envelope_s *dst_envelope = bbxs_synth_add_envelope(dst);
        *dst_envelope = *src_envelope;

        bool is_src_target = false;
        bool is_dst_target = false;

        for (int i = 0; i < src_env_target_count; ++i) {
            if (src_env_targets[i] == src_envelope->index) {
                is_src_target = true;
                break;
            }
        }

        for (int i = 0; i < dst_env_target_count; ++i) {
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

//------------------------------------------------------------------------------
// processing
//------------------------------------------------------------------------------

clap_process_status instr_device::process(const clap_process_t *process) {
    if (load_new_state_on_process.exchange(false, std::memory_order_acquire)) {
        auto state = new_state_load.load(std::memory_order_acquire);
        if (!apply_state(state))
            BBXPLUG_LOG_ERROR("process: could not apply new state");

        // send parameter changes from state load to host
        if (process->out_events) {
            for (auto id : param_id_list) {
                int err = send_param(id, process->out_events);
                if (err == 2) break;
            }
        }

        if (clap_host && clap_host->request_callback) {
            clap_host->request_callback(clap_host);
        } else {
            BBXPLUG_LOG_WARN("[audio-thread] state load: host does not support "
                             "request_callback");
        }
    }

    return device::process(process);
}

clap_process_status instr_device::run(float **output, uint32_t frame_count,
                                      uint32_t start_frame,
                                      const clap_output_events_t *out_events) {
    process_userdata inst_proc = {
        .self = this,
        .cur_sample = start_frame,
        .out_events = out_events,
    };

    bbxs_synth_set_userdata(synth, &inst_proc);
    bbxs_synth_callbacks_s *bbxs_cb = bbxs_synth_get_callback_table(synth);
    bbxs_cb->voice_end = bbxs_voice_end_cb;

    linear_gain = pow(10.0, gain / 10.0);
    double active_bpm;
    if (tempo_use_override) {
        active_bpm = tempo_override;
    } else {
        active_bpm = bpm;
    }

    active_bpm *= tempo_multiplier;

    // clamp active_bpm because if it is zero then the plugin will
    // take a (theoretically) infinite amount of time to process a tick.
    // then this means any subsequent ticks will not be processed.
    // also completely freezes processing somehow
    if (active_bpm < 1.0) {
        active_bpm = 1.0;
    }

    const double beats_per_sec = active_bpm / 60.0;
    const double sample_len = 1.0 / sample_rate;

    float *out_l = output[0];
    float *out_r = output[1];
    for (uint32_t i = 0; i < frame_count;) {
        // instrument needs a tick
        if (frames_until_next_tick == 0) {
            bbxs_tick_ctx_s tick_ctx = {
                .bpm = active_bpm,
                .beat = cur_beat,
            };

            bbxs_synth_tick(synth, &tick_ctx);

            // tick panning, eq, and fader
            bbxs_effect_tick(get_effect_module(MODULE_PANNING), &tick_ctx);
            bbxs_effect_tick(get_effect_module(MODULE_EQ), &tick_ctx);
            bbxs_effect_tick(get_effect_module(MODULE_VOLUME), &tick_ctx);

#define TICK_EFFECT(NAME)                                                      \
    if ((running_effects[EFFECT_CONTROL_IDX(NAME)] =                           \
             enabled_effects[EFFECT_CONTROL_IDX(NAME)]))                       \
    bbxs_effect_tick(get_effect_module(MODULE_##NAME), &tick_ctx)

            TICK_EFFECT(DISTORTION);
            TICK_EFFECT(BITCRUSHER);
            TICK_EFFECT(CHORUS);
            TICK_EFFECT(ECHO);
            TICK_EFFECT(REVERB);

#undef TICK_EFFECT

            frames_until_next_tick = (uint32_t)ceil(
                bbxs_calc_samples_per_tick(active_bpm, sample_rate));

            cur_beat += beats_per_sec * sample_len * frames_until_next_tick;
        }

        // render the mono audio into process_block[1]
        uint32_t frames_to_process = frame_count - i;
        if (frames_until_next_tick < frames_to_process)
            frames_to_process = frames_until_next_tick;

        bbxs_synth_run(synth, synth_mono_buffer + i, frames_to_process);

        // convert mono audio from process_block[1] into process_block[0]
        float *process_block[2];
        process_block[0] = this->process_block[0] + i;
        process_block[1] = this->process_block[1] + i;

        for (uint32_t j = 0; j < frames_to_process; ++j) {
            const float v = synth_mono_buffer[i + j];
            process_block[0][j] = v;
            process_block[1][j] = 0.0;
        }

        // perform effect processing

#define RUN_EFFECT(NAME)                                                       \
    bbxs_effect_run(get_effect_module(MODULE_##NAME), process_block,           \
                    frames_to_process)
#define RUN_OPT_EFFECT(NAME)                                                   \
    if (running_effects[EFFECT_CONTROL_IDX(NAME)]) RUN_EFFECT(NAME)

        // mono effects first
        // distortion, bitcrusher
        RUN_OPT_EFFECT(DISTORTION);
        RUN_OPT_EFFECT(BITCRUSHER);

        // eq
        RUN_EFFECT(EQ);

        // then, run panning, which converts to stereo
        RUN_EFFECT(PANNING);

        // then, stereo effects
        // chorus, echo and reverb
        RUN_OPT_EFFECT(CHORUS);
        RUN_OPT_EFFECT(ECHO);
        RUN_OPT_EFFECT(REVERB);

        // and last, volume control
        RUN_EFFECT(VOLUME);

#undef RUN_EFFECT
#undef RUN_OPT_EFFECT

        i += frames_to_process;
        inst_proc.cur_sample += frames_to_process;
        frames_until_next_tick -= frames_to_process;
    }

    // write output
    float control_gain = (float)linear_gain;
    for (uint32_t i = 0; i < frame_count; ++i) {
        output[0][i] = process_block[0][i] * control_gain;
        output[1][i] = process_block[1][i] * control_gain;
    }

    bbxs_synth_set_userdata(synth, nullptr);
    bbxs_cb->voice_end = nullptr;

    return CLAP_PROCESS_CONTINUE;
}

void instr_device::process_event(const clap_event_header_t *hdr,
                                 const clap_output_events_t *out_events) {
    if (hdr->space_id == CLAP_CORE_EVENT_SPACE_ID) {
        switch (hdr->type) {
        case CLAP_EVENT_NOTE_ON: {
            const clap_event_note_t *ev = (const clap_event_note_t *)hdr;

            begin_note(ev->key, ev->velocity, ev->note_id, ev->port_index,
                       ev->channel);
            break;
        }

        case CLAP_EVENT_NOTE_OFF: {
            const clap_event_note_t *ev = (const clap_event_note_t *)hdr;

            end_notes(ev->key, ev->note_id, ev->port_index, ev->channel);
            break;
        }

        case CLAP_EVENT_NOTE_CHOKE: {
            const clap_event_note_t *ev = (const clap_event_note_t *)hdr;
            // TODO: handle note choke
            break;
        }

        case CLAP_EVENT_NOTE_EXPRESSION: {
            const clap_event_note_expression_t *ev =
                (const clap_event_note_expression_t *)hdr;
            // TODO: handle note expression
            break;
        }

        case CLAP_EVENT_PARAM_VALUE: {
            const clap_event_param_value_t *ev =
                (const clap_event_param_value_t *)hdr;

            set_param(ev->param_id, ev->value, ev->cookie);
            // plugin_params_set_value(plug, ev->param_id, ev->value,
            //                         SEND_TO_GUI, out_events);

            break;
        }

        case CLAP_EVENT_PARAM_MOD: {
            const clap_event_param_mod_t *ev =
                (const clap_event_param_mod_t *)hdr;
            // TODO: handle parameter modulation
            break;
        }

        case CLAP_EVENT_TRANSPORT: {
            const clap_event_transport_t *ev =
                (const clap_event_transport_t *)hdr;
            process_transport(ev);
        }

        case CLAP_EVENT_MIDI: {
            const clap_event_midi_t *ev = (const clap_event_midi_t *)hdr;

            uint8_t status = ev->data[0] & 0xF0;
            uint8_t channel = ev->data[0] & 0x0F;

            // off
            if ((status == 0x80) || ((status == 0x90) && ev->data[2] == 0)) {
                end_notes(ev->data[1], -1, ev->port_index, channel);
            }

            // on
            else if (status == 0x90) {
                begin_note(ev->data[1], ev->data[2] / 127.0, -1, ev->port_index,
                           channel);
            }

            // channel mode messages
            else if (status == 0xB0) {
                // all notes off
                if (ev->data[1] == 123 && ev->data[2] == 0) {
                    end_notes(-1, -1, ev->port_index, channel);
                }
            }

            break;
        }

        case CLAP_EVENT_MIDI_SYSEX: {
            const clap_event_midi_sysex_t *ev =
                (const clap_event_midi_sysex_t *)hdr;
            // TODO: handle MIDI Sysex event
            break;
        }

        case CLAP_EVENT_MIDI2: {
            const clap_event_midi2_t *ev = (const clap_event_midi2_t *)hdr;
            // TODO: handle MIDI2 event
            break;
        }
        }
    }
}

void instr_device::process_transport(const clap_event_transport_t *ev) {
    if (ev->flags & CLAP_TRANSPORT_HAS_TEMPO) {
        bpm = ev->tempo;
    } else {
        bpm = 150.0;
    }

    bool is_playing = (ev->flags & CLAP_TRANSPORT_IS_PLAYING) != 0;

    // if playing state changed, update current beat from transport event.
    // otherwise plugin should increment cur beat on its own using bpm info.
    if (is_playing != this->is_playing) {
        if (ev->flags & CLAP_TRANSPORT_HAS_BEATS_TIMELINE) {
            int64_t beats_int = ev->song_pos_beats / CLAP_BEATTIME_FACTOR;
            int64_t beats_frac = ev->song_pos_beats % CLAP_BEATTIME_FACTOR;
            cur_beat =
                (double)beats_int + (double)beats_frac / CLAP_BEATTIME_FACTOR;
        }

        if (is_playing) bbxs_synth_begin_transport(synth, cur_beat, bpm);
    }

    this->is_playing = is_playing;
}

void instr_device::flush_params(const clap_input_events_t *in,
                                const clap_output_events_t *out) {
    uint32_t event_count = in->size(in);
    for (uint32_t evi = 0; evi < event_count; evi++) {
        const clap_event_header_t *ev_header = in->get(in, evi);
        if (ev_header->space_id != CLAP_CORE_EVENT_SPACE_ID) continue;

        switch (ev_header->type) {
        case CLAP_EVENT_PARAM_VALUE: {
            auto ev = (const clap_event_param_value_t *)ev_header;
            set_param(ev->param_id, ev->value, ev->cookie);

            break;
        }
        }
    }
}

//------------------------------------------------------------------------------
// voice handling
//------------------------------------------------------------------------------

inline bool instr_device::voice_match(const voice_data *voice, int32_t note_id,
                                      int16_t channel, int16_t port_index,
                                      int16_t key) {
    return (note_id == -1 || note_id == voice->note_id) &&
           (channel == -1 || channel == voice->channel) &&
           (port_index == -1 || port_index == voice->port_index) &&
           (key == -1 || key == voice->key);
}

void instr_device::begin_note(int16_t key, double velocity, int32_t note_id,
                              int16_t port_index, int16_t channel) {
    bbxs_voice_id bbxs_id =
        bbxs_synth_begin_note(synth, key, velocity, BBXS_NOTE_LENGTH_UNKNOWN);

    voices[bbxs_id] = {.active = true,
                       .note_id = note_id,
                       .port_index = port_index,
                       .channel = channel,
                       .key = key};

    ++active_voice_count;
}

void instr_device::end_notes(int16_t key, int32_t note_id, int16_t port_index,
                             int16_t channel) {
    for (int i = 0; i < BBXS_SYNTH_MAX_VOICES; i++) {
        voice_data *voice = &voices[i];
        if (voice->active &&
            voice_match(voice, note_id, channel, port_index, key)) {
            bbxs_synth_end_note(synth, i);
        }
    }
}

void instr_device::bbxs_voice_end_cb(bbxs_synth_s *inst, bbxs_voice_id id) {
    process_userdata *ud = (process_userdata *)bbxs_synth_get_userdata(inst);
    assert(ud);

    instr_device *self = ud->self;

    voice_data *voice = &self->voices[id];
    voice->active = false;
    self->active_voice_count--;

    clap_event_note_t ev = {
        .header =
            {
                .size = sizeof(ev),
                .time = ud->cur_sample,
                .type = CLAP_EVENT_NOTE_END,
            },
        .note_id = voice->note_id,
        .port_index = voice->port_index,
        .channel = voice->channel,
        .key = voice->key,
    };

    ud->out_events->try_push(ud->out_events, (clap_event_header_t *)&ev);

    // char str[128];
    // snprintf(str, 128, "sample: %i", ud->cur_sample);
    // ud->plugin->host_log->log(ud->plugin->host, CLAP_LOG_DEBUG, str);
}

//------------------------------------------------------------------------------
// state save/load
//------------------------------------------------------------------------------

static bool stream_write(const clap_ostream_t *stream, const void *data,
                         size_t sz) {
    const uint8_t *p = (const uint8_t *)data;
    while (sz) {
        int64_t c = stream->write(stream, p, sz);
        if (c == -1) return false;
        p += c;
        sz -= c;
    }
    return true;
}

static bool stream_read(const clap_istream_t *stream, void *data, size_t sz) {
    uint8_t *p = (uint8_t *)data;
    while (sz) {
        int64_t c = stream->read(stream, p, sz);
        if (c == -1 || c == 0) return false;
        p += c;
        sz -= c;
    }
    return true;
}

// write primitive type in little-endian
// return -1 on error
template <typename T>
static int64_t stream_write_prim(const clap_ostream_t *stream, const T data) {
    if (endianness() == LITTLE_ENDIAN) {
        size_t written = 0;
        uint8_t *p = (uint8_t *)&data;

        while (written < sizeof(T)) {
            int64_t res = stream->write(stream, p, sizeof(T) - written);
            if (res <= 0) return -1;
            written += res;
            p += res;
        }

        assert(written == sizeof(T));
        if (written != sizeof(T)) return false;
        return written;
    } else {
        size_t written = 0;

        uint8_t *base = (uint8_t *)&data;
        for (uint8_t *p = base + sizeof(T) - 1; p >= base; p--) {
            int64_t res = stream->write(stream, p, sizeof(uint8_t));
            if (res <= 0) return -1;
            written += res;
        }

        assert(written == sizeof(T));
        return written;
    }
}

// read primitive type in little-endian.
// return -1 on error
template <typename T>
static int64_t stream_read_prim(const clap_istream_t *stream, const T *data) {
    if (endianness() == LITTLE_ENDIAN) {
        size_t read = 0;

        uint8_t *p = (uint8_t *)data;
        while (read < sizeof(T)) {
            int64_t res = stream->read(stream, p, sizeof(T) - read);
            if (res <= 0) return -1;
            read += res;
        }

        assert(read == sizeof(T));
        if (read != sizeof(T)) return false;
        return read;
    } else {
        int64_t read = 0;

        uint8_t *base = (uint8_t *)data;
        for (uint8_t *write = base + sizeof(T) - 1; write >= base; write--) {
            int64_t res = stream->read(stream, write, sizeof(uint8_t));
            if (res == 0) break;
            if (res == -1) return -1;
            read += res;
        }

        return read;
    }
}

#define STATE_SAVE_VER 0
#define ERRCHK(v)                                                              \
    if ((v) == -1) return false
#define STREAM_WRITE(DATA, TYPE)                                               \
    ERRCHK(stream_write_prim<TYPE>(stream, (TYPE)DATA))
#define STREAM_READ(VAR, TYPE)                                                 \
    do {                                                                       \
        static_assert(sizeof(VAR) == sizeof(TYPE));                            \
        if (stream_read_prim<TYPE>(stream, &VAR) != sizeof(VAR)) return false; \
    } while (0)

bool instr_device::save_state(const clap_ostream_t *stream) const {
    // write save format revision (single number)
    STREAM_WRITE(STATE_SAVE_VER, uint32_t);

    // write synth version
    uint32_t synth_maj, synth_min, synth_rev;
    bbxs_version(&synth_maj, &synth_min, &synth_rev);
    STREAM_WRITE(synth_maj, uint32_t);
    STREAM_WRITE(synth_min, uint32_t);
    STREAM_WRITE(synth_rev, uint32_t);

    // write instrument type
    STREAM_WRITE(this->type, uint8_t);

    // write instrument parameter data
    std::vector<param_id> valid_ids;

    for (param_id pid : param_id_list) {
        if (pid == INVALID_PARAMETER_ID) return false;
        // don't write the synth type parameter, because we already do that in
        // the header
        if (pid == BBXPLUG_CTLPARAM(SYNTH, TYPE)) continue;

        const param_data *data;
        {
            const auto &hIt = param_database.find(pid);
            if (hIt == param_database.end()) continue;
            data = &hIt->second;
        }

        if (data->inactive) continue;

        valid_ids.push_back(pid);
    }

    // write parameter count
    STREAM_WRITE(valid_ids.size(), uint32_t);

    // write the parameters
    for (param_id pid : valid_ids) {
        // get param info
        param_info info = get_param_info(pid);

        // write parameter id (string)
        stream_write(stream, info.info->id, sizeof(info.info->id));

        // write parameter value
        double value;
        if (!get_param(pid, &value, info.cookie)) return false;

        STREAM_WRITE(value, double);
    }

    // write envelope data
    uint8_t envelope_count = bbxs_synth_envelope_count(synth);
    STREAM_WRITE(envelope_count, uint8_t);

    for (uint8_t i = 0; i < envelope_count; ++i) {
        const bbxs_envelope_s *env = bbxs_synth_get_envelope(synth, i);
        if (env == nullptr) return false;

        STREAM_WRITE(env->index, uint8_t);
        STREAM_WRITE(env->curve_preset, uint8_t);
    }

    // write exstate data
    size_t exstate_sz = bbxs_synth_get_exstate_size(type);
    if (exstate_sz != 0) {
        std::vector<std::byte> buf;
        const auto writer = [](const void *data, size_t size, void *ud) -> int {
            auto buf = (std::vector<std::byte> *)ud;
            auto p = (const std::byte *)data;
            buf->insert(buf->end(), p, p + size);
            return 0;
        };
        int stat = bbxs_synth_serialize_exstate(synth, writer, &buf);
        if (stat) return false;

        STREAM_WRITE(buf.size(), uint32_t);
        stream_write(stream, buf.data(), buf.size());
    } else {
        STREAM_WRITE(0, uint32_t);
    }

    return true;
}

#define READCHK(STREAM, ADDR, SIZE)                                            \
    if (stream_read_prim(STREAM, ADDR, SIZE) != SIZE) goto error

#define ERROR()                                                                \
    do {                                                                       \
        __debugbreak();                                                        \
        return false;                                                          \
    } while (0)

bool instr_device::load_state(const clap_istream_t *stream) {
    // read versions; do strict version checking for now.
    uint32_t save_version;
    STREAM_READ(save_version, uint32_t);
    if (save_version != STATE_SAVE_VER) ERROR();

    // read and skip synth version
    uint32_t synth_maj;
    uint32_t synth_min;
    uint32_t synth_rev;
    STREAM_READ(synth_maj, uint32_t);
    STREAM_READ(synth_min, uint32_t);
    STREAM_READ(synth_rev, uint32_t);

    state_load_payload new_state{};

    // read instrument type
    STREAM_READ(new_state.type, uint8_t);
    bbxs_synth_type_e new_synth_type = (bbxs_synth_type_e)new_state.type;

    uint32_t param_count;
    STREAM_READ(param_count, uint32_t);

    for (uint32_t i = 0; i < param_count; ++i) {
        // read string id
        char pid_str[8];
        if (!stream_read(stream, pid_str, sizeof(pid_str))) ERROR();

        // get id of parameter with this string id
        param_id found_pid = INVALID_PARAMETER_ID;
        const bbxs_param_info_s *info = NULL;
        // first, scan non-synth parameters
        for (const auto &[pid, vinfo] : param_database) {
            int space = pid >> PARAM_GLOBAL_INDEX_SHIFT;
            if (space == MODULE_SYNTH) continue;
            if (!vinfo.info) ERROR();

            if (!memcmp(pid_str, vinfo.info->id, sizeof(pid_str))) {
                found_pid = pid;
                break;
            }
        }

        // not found. should be a synth parameter then.
        if (found_pid == INVALID_PARAMETER_ID) {
            unsigned param_count = bbxs_synth_param_count(new_synth_type);
            for (unsigned i = 0; i < param_count; i++) {
                auto info = bbxs_synth_param_info(new_synth_type, i);
                if (!info) ERROR();

                if (!memcmp(pid_str, info->id, sizeof(pid_str))) {
                    found_pid = param_global_id(MODULE_SYNTH, i);
                    break;
                }
            }
        }

        if (found_pid == INVALID_PARAMETER_ID) ERROR();
        // skip synth param type if found because it's already written in the
        // header, although ideally this case shouldn't run.
        if (found_pid == BBXPLUG_CTLPARAM(SYNTH, TYPE)) continue;

        // read value
        double value;
        STREAM_READ(value, double);
        new_state.params.push_back({found_pid, value});
    }

    // read envelopes
    uint8_t envelope_count;
    STREAM_READ(envelope_count, uint8_t);

    new_state.envelopes.resize(envelope_count);
    for (uint8_t i = 0; i < envelope_count; ++i) {
        uint8_t index, curve_preset;
        STREAM_READ(index, uint8_t);
        STREAM_READ(curve_preset, uint8_t);

        new_state.envelopes[i] = {
            .index = index,
            .curve_preset = curve_preset,
        };
    }

    // read exstate data
    uint32_t exstate_size;
    STREAM_READ(exstate_size, uint32_t);

    if (exstate_size != 0) {
        new_state.exstate.resize(exstate_size);
        if (!stream_read(stream, new_state.exstate.data(), exstate_size))
            ERROR();
    }

    // now, load the new state into the plugin.
    // - it is not safe to modify the synth/effects state while the plugin is
    //   processing, so the audio thread must apply the new state. if a type
    //   change is requested, the plugin must be restarted.
    // - it is not safe to reallocate the synthesizer while the plugin is
    //   active, so if a type change is requested, the plugin must be restarted.
    // - in any other case it should be safe for this thread to apply the new
    //   state.
    bool type_change = new_state.type != this->type;
    if ((is_active && type_change) ||
        is_processing.load(std::memory_order_relaxed)) {
        state_load_payload *alloc = new state_load_payload{};
        alloc->type = new_state.type;
        alloc->params = std::move(new_state.params);
        alloc->envelopes = std::move(new_state.envelopes);
        alloc->exstate = std::move(new_state.exstate);

        // if an instrument type needs to be changed, then request a restart so
        // that the new state will be loaded before reactivation.
        if (type_change) {
            if (clap_host && clap_host->request_restart) {
                allocated_state_loads.push_back(alloc);
                if (auto *st = new_state_load.exchange(
                        alloc, std::memory_order_release))
                    st->free.store(true, std::memory_order_relaxed);
                load_new_state_on_restart = true;
                clap_host->request_restart(
                    clap_host); // TODO: flush parameter changes after the
                                // restart? wait no why isn't it working what.
            } else {
                BBXPLUG_LOG_ERROR(
                    "state load failed: host does not support request-restart");
                delete alloc;
                ERROR();
            }

        } else {
            // otherwise, trigger the new state to be loaded on the next call to
            // process (which should be called on the audio thread)
            allocated_state_loads.push_back(alloc);
            if (auto *st =
                    new_state_load.exchange(alloc, std::memory_order_release))
                st->free.store(true, std::memory_order_relaxed);
            load_new_state_on_process.store(true, std::memory_order_release);
        }
    } else {
        bool s = !apply_state(&new_state);
        free_state_load_allocations();
        if (!s) ERROR();
    }

    return true;
}

bool instr_device::apply_state(state_load_payload *state) {
    if (state->type != type) {
        constexpr size_t synth_type_values_len =
            sizeof(synth_type_values) / sizeof(*synth_type_values);
        for (size_t i = 0; i < synth_type_values_len; i++) {
            if (synth_type_values[i] == state->type) {
                new_type_index = i;
                goto _break;
            }
        }
        BBXPLUG_LOG_ERROR("apply_state: could not find index for type");
        goto error;
    _break:;

        commit_type_switch();
    }

    // load parameters
    for (const auto &data : state->params) {
        if (!set_param(data.id, data.value, nullptr)) {
            BBXPLUG_LOG_ERROR("apply_state: could not set param %u. aborting.",
                              data.id);
            goto error;
        }
    }

    // load envelope data
    bbxs_synth_clear_envelopes(synth);
    for (const auto &data : state->envelopes) {
        bbxs_envelope_s *env = bbxs_synth_add_envelope(synth);
        if (!env) {
            BBXPLUG_LOG_ERROR(
                "apply_state: could not add all envelopes. aborting.");
            goto error;
        }

        env->index = (bbxs_envelope_compute_index_e)data.index;
        env->curve_preset = data.curve_preset;
    }

    // load exstate data
    if (!state->exstate.empty()) {
        struct reader_ud_s {
            const std::byte *buf;
            const std::byte *end;
        } reader_ud{.buf = state->exstate.data(),
                    .end = &state->exstate.back() + 1};

        const auto reader = [](void *data, size_t size, void *userdata) {
            auto state = (reader_ud_s *)userdata;
            if (state->buf + size > state->end) return 1;
            memcpy(data, state->buf, size);
            state->buf += size;
            return 0;
        };
        bbxs_serialize_status_e stat =
            bbxs_synth_deserialize_exstate(synth, reader, &reader_ud);

        if (stat != BBXS_SERIALIZE_STATUS_OK) {
            const char *err_name;
            switch (stat) {
            case BBXS_SERIALIZE_STATUS_NO_DATA:
                err_name = "no data";
                break;
            case BBXS_SERIALIZE_STATUS_IO_ERROR:
                err_name = "io error";
                break;
            case BBXS_SERIALIZE_STATUS_INVALID:
                err_name = "invalid";
            default:
                err_name = "unknown";
                break;
            }

            BBXPLUG_LOG_ERROR("apply_state: could not apply exstate (%s)",
                              err_name);
            goto error;
        }
    }

    bool return_value;
    return_value = true;
    if (false) { // lol
    error:
        return_value = false;
    }
    state->free.store(true, std::memory_order_relaxed);
    // TODO: sync GUI here
    return return_value;
}

void instr_device::free_state_load_allocations() {
    for (ptrdiff_t i = allocated_state_loads.size() - 1; i >= 0; i--) {
        state_load_payload *payload = allocated_state_loads[i];
        if (payload->free.load(std::memory_order_relaxed)) {
            // only the main thread can modify new_state_load, so I think this
            // should be okay.
            if (payload == new_state_load.load(std::memory_order_relaxed))
                new_state_load.store(nullptr, std::memory_order_relaxed);

            delete payload;
            allocated_state_loads.erase(allocated_state_loads.begin() + i);
            BBXPLUG_LOG_DEBUG("freed 1 state load allocation");
        }
    }
}

//------------------------------------------------------------------------------

static int get_synth_type_index(bbxs_synth_type_e type) {
    int type_idx = -1;
    for (int i = 0; i < BBXS_SYNTH_COUNT; ++i) {
        if (synth_type_values[i] == type) type_idx = i;
    }

    return type_idx;
}