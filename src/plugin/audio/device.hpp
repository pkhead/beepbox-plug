#pragma once

#include <beepbox_synth.h>
#include <clap/clap.h>
#include <cstdint>

#include "../log_source.hpp"
#include "../params.hpp"

namespace bbxplug::audio {

// A synthesizer or effect device, complete with a parameter list.
class device : public log_source {
  public:
    enum type { TYPE_SYNTH, TYPE_EFFECT };
    enum event_type {
        EVENT_TYPE_PARAM_CHANGE,
        EVENT_TYPE_RESTART,
        EVENT_TYPE_TEMPO_CHANGE,
    };
    struct event_data {
        event_type type;
        union {
            param_id param_id;
            double new_tempo;
        };
    };
    typedef void (*event_callback)(const event_data &ev, void *userdata);

    device() {}
    ~device(){};

    virtual type get_type() const = 0;
    // return the primary bbxs object. if get_type() returns SYNTH, it should be
    // a bbxs_synth_s. if get_type() returns EFFECT, it should be a
    // bbxs_effect_s.
    virtual void *get_bbxs_object() const = 0;

    virtual void on_main_thread() {};

    virtual bool activate(double sample_rate, uint32_t max_frames_count) = 0;
    virtual void deactivate() = 0;
    virtual bool start_processing() { return true; }
    virtual void stop_processing() {}

    virtual clap_process_status process(const clap_process_t *process);
    virtual void process_event(const clap_event_header_t *hdr,
                               const clap_output_events_t *out_events) {}

    virtual uint32_t param_count() = 0;
    virtual param_id get_param_id(uint32_t index) const = 0;
    virtual param_info get_param_info(param_id id) const = 0;
    virtual bool set_param(param_id id, double value, void *cookie) = 0;
    virtual bool get_param(param_id id, double *value,
                           const void *cookie) const = 0;
    void flush_params(const clap_input_events_t *in,
                      const clap_output_events_t *out);

    virtual bool save_state(const clap_ostream_t *stream) const {
        return false;
    };
    virtual bool load_state(const clap_istream_t *stream) { return false; };

    inline double get_song_tempo() const noexcept { return _song_tempo; }

    /// run this callback when an event from the plugin is triggered (e.g. host
    /// parameter change).
    inline void set_event_callback(event_callback cb, void *userdata) {
        _event_cb = cb;
        _event_cb_userdata = userdata;
    }

  protected:
    virtual void process_transport(const clap_event_transport *transport);
    virtual clap_process_status run(float **output, uint32_t frame_count,
                                    uint32_t start_frame,
                                    const clap_output_events_t *out_events) = 0;

    /// dispatch an event to the plugin
    inline void dispatch_event(const event_data &ev) const {
        if (_event_cb) _event_cb(ev, _event_cb_userdata);
    }

  private:
    event_callback _event_cb{};
    void *_event_cb_userdata{};
    double _song_tempo = 150.0;
};

} // namespace bbxplug::audio