#include "log_source.hpp"

#include <cstdarg>
#include <cstdio>

using namespace bbxplug;

void log_source::set_log_handler(log_source::log_handler handler,
                                 void *userdata) {
    _log_handler_func = handler;
    _log_handler_userdata = userdata;
}

void log_source::log_msg(clap_log_severity kind, const char *fmt, ...) const {
    if (!_log_handler_func) return;

    va_list va;
    va_start(va, fmt);

    static thread_local char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt, va);
    _log_handler_func(kind, buf, _log_handler_userdata);

    va_end(va);
}