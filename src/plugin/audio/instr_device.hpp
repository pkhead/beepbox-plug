#pragma once

#include <atomic>
#include <beepbox_synth.h>
#include <clap/clap.h>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "device.hpp"

namespace bbxplug::audio {

// synth + effect chain
class instr_device : public device {
    static_assert(std::atomic<void *>::is_always_lock_free);
    static_assert(std::atomic_bool::is_always_lock_free);

  public:
    const clap_host_t *clap_host = nullptr;
    const clap_host_params_t *clap_host_params = nullptr;

    instr_device(bbxs_context_s *ctx);
    ~instr_device();

    device::type get_type() const override;

    bool init(bbxs_synth_type_e type, bool enable_switching);

    void *get_bbxs_object() const override;
    void on_main_thread() override;

    bool activate(double sample_rate, uint32_t max_frames_count) override;
    void deactivate() override;
    bool start_processing() override;
    void stop_processing() override;

    clap_process_status process(const clap_process_t *process) override;
    void process_event(const clap_event_header_t *hdr,
                       const clap_output_events_t *out_events) override;

    void set_effect_active(bbxs_effect_type_e effect, bool value);
    // bool instr_is_module_active(const instrument_s *instr, instr_module_e
    // module);

    uint32_t param_count() override;
    param_id get_param_id(uint32_t index) const override;
    param_info get_param_info(param_id id) const override;
    bool set_param(param_id id, double value, void *cookie) override;
    bool get_param(param_id id, double *value,
                   const void *cookie) const override;

    bool save_state(const clap_ostream_t *stream) const override;
    bool load_state(const clap_istream_t *stream) override;

  protected:
    struct voice_data {
        bool active;

        int32_t note_id;
        int16_t port_index;
        int16_t channel;
        int16_t key;
    };

    struct process_userdata {
        instr_device *self;
        uint32_t cur_sample;
        const clap_output_events_t *out_events;
    };

    struct state_load_payload {
        struct param_data {
            param_id id;
            double value;
        };
        struct envelope_data {
            uint8_t index;
            uint8_t curve_preset;
        };

        std::atomic_bool free;
        uint8_t type;
        std::vector<param_data> params;
        std::vector<envelope_data> envelopes;
        std::vector<std::byte> exstate;
    };

    struct param_cookie {
        enum param_type {
            TYPE_FLOAT64,
            TYPE_INT,
            TYPE_BOOL,
            TYPE_FUNC,
            TYPE_BBXS_SYNTH_PARAM_DOUBLE,
            TYPE_BBXS_SYNTH_PARAM_INT,
            TYPE_BBXS_EFFECT_PARAM_DOUBLE,
            TYPE_BBXS_EFFECT_PARAM_INT,
        } type;
        void *userdata;

        bool (*set)(param_id id, double value, void *ud);
        bool (*get)(param_id id, double *value, void *ud);
    };

    struct param_data {
        bool inactive;
        const bbxs_param_info_s *info;
        param_cookie cookie;
    };

    static constexpr bbxs_synth_type_e synth_type_values[BBXS_SYNTH_COUNT] = {
        BBXS_SYNTH_CHIP,      BBXS_SYNTH_PULSE_WIDTH,   BBXS_SYNTH_SUPERSAW,
        BBXS_SYNTH_HARMONICS, BBXS_SYNTH_PICKED_STRING, BBXS_SYNTH_SPECTRUM,
        BBXS_SYNTH_FM,        BBXS_SYNTH_CUSTOM_CHIP,   BBXS_SYNTH_NOISE,
    };

    bbxs_synth_type_e type;
    uint8_t type_index;
    uint8_t new_type_index;
    std::atomic_bool is_processing = false;
    bool is_active = false;

    bbxs_context_s *bbxs_ctx = nullptr;
    bbxs_synth_s *synth = nullptr;

    bbxs_effect_s *effect_modules[MODULE_EFFECT_COUNT];
    bool enabled_effects[EFFECT_CONTROL_PARAM__COUNT] = {};
    // when effects are added, they must wait until the next tick to begin
    // processing. these bools determine whether or not said effect is fully
    // active or not.
    bool running_effects[EFFECT_CONTROL_PARAM__COUNT] = {};

    uint32_t frames_until_next_tick = 0;

    // mono output buffer for the synth (is nullptr if the synth module is not
    // present)
    float *synth_mono_buffer = nullptr;

    // stereo processing block (effect processing is done in-place)
    // process_block[0] is the left channel, and process_block[1] is the right.
    float *process_block[2] = {nullptr, nullptr};
    float *process_block_alloc = nullptr;

    double sample_rate = 0.0;
    double cur_beat = 0.0;
    bool is_playing = false;

    double gain = 0.0;
    bool use_song_tempo = true;
    double tempo_multiplier = 1.0;
    double custom_tempo = 150.0;
    int song_base_key = 0; // [0, 12)

    // derived from gain property
    double linear_gain = 1.0;

    // tracked voices
    voice_data voices[BBXS_SYNTH_MAX_VOICES];
    int8_t active_voice_count = 0;

    std::vector<param_id> param_id_list;
    // important: modifying this list or calling init_params will invalidate all
    // cookies, leaving them as dangling pointers.
    std::unordered_map<param_id, param_data> param_database;

    // main thread: r/w
    std::vector<state_load_payload *> allocated_state_loads;
    // main thread: r/w; audio thread: r
    std::atomic<state_load_payload *> new_state_load = nullptr;
    // main thread: r/w; audio thread: r/w
    std::atomic_bool load_new_state_on_process = false;

    bool load_new_state_on_restart = false;

    // for when the user is updating the vibrato preset parameter
    bool is_vibrato_preset_touched = false;
    bool sent_vibrato_param_gestures = false;

    // for when the user has updated a custom vibrato slider while a preset is
    // selected
    bool is_vibrato_param_touched = false;
    bool sent_vibrato_preset_gesture = false;

    static bool param_cookie_set(const param_cookie *cookie, param_id id,
                                 double value);
    static bool param_cookie_get(const param_cookie *cookie, param_id id,
                                 double *value);
    static bool copy_synth_config(const bbxs_synth_s *src, bbxs_synth_s *dst);
    // 0 = success; 1 = invalid parameter; 2 = stream error
    int send_param(param_id id, const clap_output_events_t *out);
    void init_params();

    inline bbxs_effect_s *
    get_effect_module(param_module module) const noexcept {
        return effect_modules[module - MODULE_FIRST_EFFECT];
    }

    void begin_note(int16_t key, double velocity, int32_t note_id,
                    int16_t port_index, int16_t channel);
    void end_notes(int16_t key, int32_t note_id, int16_t port_index,
                   int16_t channel);
    /// any param-set event should be handled here, because modifying the
    /// vibrato preset parameter should also modify the custom vibrato
    /// parameters.
    void handle_param_value_event(const clap_event_param_value_t &ev,
                                  const clap_output_events_t *out_events);
    void handle_gesture_begin(const clap_event_param_gesture_t &ev,
                              const clap_output_events_t *out_events);
    void handle_gesture_end(const clap_event_param_gesture_t &ev,
                            const clap_output_events_t *out_events);

    clap_process_status run(float **output, uint32_t frame_count,
                            uint32_t start_frame,
                            const clap_output_events_t *out_events) override;
    void process_transport(const clap_event_transport *transport) override;

    static inline bool voice_match(const voice_data *voice, int32_t note_id,
                                   int16_t channel, int16_t port_index,
                                   int16_t key);
    static void bbxs_voice_end_cb(bbxs_synth_s *inst, bbxs_voice_id id);

    bool commit_type_switch(bool request_gui_resync);
    bool apply_state(state_load_payload *state);
    void free_state_load_allocations();
    /// update custom vibrato parameters with the values of this preset. the
    /// synth engine already prioritizes the preset over the custom parameters;
    /// this is just for user convenience.
    bool apply_vibrato_preset(bbxs_vibrato_preset_e preset);
};
} // namespace bbxplug::audio