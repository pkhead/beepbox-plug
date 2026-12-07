#pragma once
#include <atomic>
#include <beepbox_synth.h>
#include <clap/clap.h>
#include <cstdint>
#include <plugwin/window.hpp>
#include <unordered_map>
#include <vector>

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
    EVENT_TYPE_UPDATE_ENVELOPE,
    EVENT_TYPE_UPDATE_EXSTATE,
};

struct event_exstate_payload {
    std::atomic_bool is_free;
    std::byte data[];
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
        } update_envelope;

        struct {
            uint8_t module_index;
            bool active_state;
        } update_module;

        event_exstate_payload *exstate;
    };
};

class controller : public log_source {
  public:
    controller(const clap_host_t *host, audio::device *device,
               bbxs_context_s *bbxs_ctx);
    ~controller();

    void sync_plugin_state();

    // returns true if work was done. this is so the display can then update
    // in consequence.
    bool idle();

    inline audio::device *get_device() const { return device; }
    inline bbxs_synth_type_e get_synth_type() const { return synth_type; }
    inline bbxs_context_s *get_bbxs_ctx() const { return bbxs_ctx; }

    inline double get_param(param_id id) {
        const auto &it = params.find(id);
        if (it == params.end()) return NAN;
        return it->second;
    }

    void param_gesture_begin(param_id id);
    void param_change(param_id id, double new_value, bool plugin_sync = true);
    void param_gesture_end(param_id id);

    inline int get_envelope_count() const { return (int)envelopes.size(); }

    inline void add_envelope() {
        envelopes.push_back(bbxs_envelope_s{});
        enqueue_out_event({.type = EVENT_TYPE_ADD_ENVELOPE});
    }

    inline void remove_envelope(uint32_t idx) {
        enqueue_out_event({
            .type = EVENT_TYPE_REMOVE_ENVELOPE,
            .envelope_removal = {.index = idx},
        });
        envelopes.erase(envelopes.begin() + idx);
    }

    inline bbxs_envelope_s get_envelope(uint32_t idx) const {
        return envelopes[idx];
    }

    inline void update_envelope(uint32_t idx, bbxs_envelope_s env) {
        envelopes[idx] = env;
        enqueue_out_event({
            .type = EVENT_TYPE_UPDATE_ENVELOPE,
            .update_envelope = {.index = idx, .envelope = env},
        });
    }

    void *get_exstate(size_t *size);
    void invalidate_exstate();

    inline double get_song_tempo() const noexcept { return song_tempo; }

    std::vector<bbxs_envelope_s> envelopes;

    // -- thread-safe stuff --
    inline void request_resync() {
        is_resync_requested.store(true, std::memory_order_release);
    }
    /// dequeue output event. this function is thread-safe.
    inline bool dequeue_event(event_data *ev) {
        return out_events.dequeue(*ev);
    }
    inline void set_song_tempo(double value) {
        song_tempo = value;
        did_song_tempo_change.store(true, std::memory_order_release);
    }
    void mark_param_dirty(param_id id);
    // ------------------------

  protected:
    const clap_host_t *const host;
    audio::device *const device;
    bbxs_context_s *const bbxs_ctx;

    bool enqueue_out_event(const event_data &event);

    struct param_dirty_list_entry {
        param_id id;
        std::atomic_bool is_dirty;
    };

    bbxs_synth_type_e synth_type = (bbxs_synth_type_e)-1;
    std::unordered_map<param_id, double> params;
    std::vector<std::byte> exstate;
    double song_tempo = 150.0;
    std::atomic_bool did_song_tempo_change = false;

    concurrent_queue<event_data, 128> out_events;
    // when gui_to_plugin gets backed up, events get put into this list. this
    // list tries to flush whenever idle is called.
    std::vector<event_data> out_events_overflow;
    std::vector<event_exstate_payload *> sent_exstate_payloads;

    // can't be STL container because of atomic_bool move semantics
    param_dirty_list_entry *param_dirty_list;
    int param_dirty_list_capacity;
    int param_dirty_list_count;

    std::atomic_bool is_resync_requested;
};

} // namespace bbxplug::gui