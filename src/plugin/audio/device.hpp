#pragma once

#include <beepbox_synth.h>
#include <clap/clap.h>
#include <cstdint>

#include "../params.hpp"

#define BBXPLUG_LOG_DEBUG(FMT, ...) log(CLAP_LOG_DEBUG, FMT, ##__VA_ARGS__)
#define BBXPLUG_LOG_INFO(FMT, ...) log(CLAP_LOG_INFO, FMT, ##__VA_ARGS__)
#define BBXPLUG_LOG_WARN(FMT, ...) log(CLAP_LOG_WARNING, FMT, ##__VA_ARGS__)
#define BBXPLUG_LOG_ERROR(FMT, ...) log(CLAP_LOG_ERROR, FMT, ##__VA_ARGS__)
#define BBXPLUG_LOG_FATAL(FMT, ...) log(CLAP_LOG_FATAL, FMT, ##__VA_ARGS__)

namespace bbxplug::audio {

// A synthesizer or effect device, complete with a parameter list.
class device {
  public:
    enum type { TYPE_SYNTH, TYPE_EFFECT };
    typedef void (*log_handler)(clap_log_severity kind, const char *msg,
                                void *ud);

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

    virtual uint32_t param_count() = 0;
    virtual param_id get_param_id(uint32_t index) const = 0;
    virtual param_info get_param_info(param_id id) const = 0;
    virtual bool set_param(param_id id, double value, void *cookie) = 0;
    virtual bool get_param(param_id id, double *value,
                           const void *cookie) const = 0;
    virtual void flush_params(const clap_input_events_t *in,
                              const clap_output_events_t *out) {};

    virtual bool save_state(const clap_ostream_t *stream) const {
        return false;
    };
    virtual bool load_state(const clap_istream_t *stream) { return false; };

    void set_log_handler(log_handler handler, void *userdata);

  protected:
    virtual void process_transport(const clap_event_transport *transport) {};
    virtual void process_event(const clap_event_header_t *hdr,
                               const clap_output_events_t *out_events) {}
    virtual clap_process_status run(float **output, uint32_t frame_count,
                                    uint32_t start_frame,
                                    const clap_output_events_t *out_events) = 0;

    void log(clap_log_severity kind, const char *fmt, ...);

  private:
    log_handler _log_handler_func = nullptr;
    void *_log_handler_userdata;
};

} // namespace bbxplug