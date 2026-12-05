#pragma once

#include <clap/clap.h>

#define BBXPLUG_LOG_DEBUG(FMT, ...) log_msg(CLAP_LOG_DEBUG, FMT, ##__VA_ARGS__)
#define BBXPLUG_LOG_INFO(FMT, ...) log_msg(CLAP_LOG_INFO, FMT, ##__VA_ARGS__)
#define BBXPLUG_LOG_WARN(FMT, ...) log_msg(CLAP_LOG_WARNING, FMT, ##__VA_ARGS__)
#define BBXPLUG_LOG_ERROR(FMT, ...) log_msg(CLAP_LOG_ERROR, FMT, ##__VA_ARGS__)
#define BBXPLUG_LOG_FATAL(FMT, ...) log_msg(CLAP_LOG_FATAL, FMT, ##__VA_ARGS__)

namespace bbxplug {

class log_source {
  public:
    typedef void (*log_handler)(clap_log_severity kind, const char *msg,
                                void *ud);

    void set_log_handler(log_handler handler, void *userdata);

  protected:
    void log_msg(clap_log_severity kind, const char *fmt, ...) const;

  private:
    log_handler _log_handler_func = nullptr;
    void *_log_handler_userdata;
};

} // namespace bbxplug