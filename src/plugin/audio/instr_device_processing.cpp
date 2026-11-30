#include <cassert>

#include "instr_device.hpp"

using namespace bbxplug::audio;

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
    if ((running_effects[BBXPLUG_EFFECT_CONTROL_IDX(NAME)] =                   \
             enabled_effects[BBXPLUG_EFFECT_CONTROL_IDX(NAME)]))               \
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
    if (running_effects[BBXPLUG_EFFECT_CONTROL_IDX(NAME)]) RUN_EFFECT(NAME)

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