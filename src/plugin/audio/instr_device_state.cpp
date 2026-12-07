#include <cassert>
#include <cstring>

#include "../system.hpp"
#include "instr_device.hpp"

using namespace bbxplug::audio;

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
    bbxs_u16 synth_maj, synth_min, synth_rev;
    bbxs_version(&synth_maj, &synth_min, &synth_rev);
    STREAM_WRITE(synth_maj, bbxs_u16);
    STREAM_WRITE(synth_min, bbxs_u16);
    STREAM_WRITE(synth_rev, bbxs_u16);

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
    bbxs_u16 synth_maj;
    bbxs_u16 synth_min;
    bbxs_u16 synth_rev;
    STREAM_READ(synth_maj, bbxs_u16);
    STREAM_READ(synth_min, bbxs_u16);
    STREAM_READ(synth_rev, bbxs_u16);

    state_load_payload new_state{};

    // read instrument type
    STREAM_READ(new_state.type, uint8_t);
    bbxs_synth_type_e new_synth_type = (bbxs_synth_type_e)new_state.type;
    if (new_synth_type >= BBXS_SYNTH_COUNT) ERROR();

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
        bool s = apply_state(&new_state);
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

        commit_type_switch(false);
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
        bbxs_status_e stat =
            bbxs_synth_deserialize_exstate(synth, reader, &reader_ud);

        if (stat != BBXS_STATUS_OK) {
            const char *err_name;
            switch (stat) {
            case BBXS_STATUS_SERIALIZE_NO_EXSTATE:
                err_name = "no exstate";
                break;
            case BBXS_STATUS_IO_ERROR:
                err_name = "io error";
                break;
            case BBXS_STATUS_INVALID:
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
    dispatch_event({
        .type = EVENT_TYPE_RESTART,
    });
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