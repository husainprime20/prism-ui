// engine/core/log.cpp
#include "engine/core/log.h"

#include <cstdio>
#include <mutex>

namespace prism {
namespace {

std::mutex g_mutex;
LogSink g_sink = nullptr;
void* g_sink_user = nullptr;
LogLevel g_min_level = LogLevel::Info;

const char* level_tag(LogLevel level) {
    switch (level) {
    case LogLevel::Debug: return "debug";
    case LogLevel::Info: return "info";
    case LogLevel::Warn: return "warn";
    case LogLevel::Error: return "error";
    }
    return "?";
}

void default_sink(LogLevel level, const char* message, void*) {
    std::fprintf(stderr, "[prismgui:%s] %s\n", level_tag(level), message);
}

} // namespace

void set_log_sink(LogSink sink, void* user_data) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_sink = sink;
    g_sink_user = user_data;
}

void set_log_level(LogLevel min_level) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_min_level = min_level;
}

LogLevel log_level() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_min_level;
}

void log_message(LogLevel level, const char* fmt, ...) {
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (static_cast<int>(level) < static_cast<int>(g_min_level)) {
            return;
        }
    }
    char buffer[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    std::lock_guard<std::mutex> lock(g_mutex);
    LogSink sink = g_sink ? g_sink : &default_sink;
    sink(level, buffer, g_sink_user);
}

} // namespace prism
