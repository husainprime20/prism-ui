// engine/core/log.h — lightweight leveled logging with a replaceable sink.
#pragma once

#include <cstdarg>

namespace prism {

enum class LogLevel { Debug = 0, Info = 1, Warn = 2, Error = 3 };

using LogSink = void (*)(LogLevel level, const char* message, void* user_data);

// Installs a custom sink (pass nullptr to restore the default stderr sink).
void set_log_sink(LogSink sink, void* user_data);
void set_log_level(LogLevel min_level);
LogLevel log_level();

void log_message(LogLevel level, const char* fmt, ...);

#define PRISM_LOG_DEBUG(...) ::prism::log_message(::prism::LogLevel::Debug, __VA_ARGS__)
#define PRISM_LOG_INFO(...) ::prism::log_message(::prism::LogLevel::Info, __VA_ARGS__)
#define PRISM_LOG_WARN(...) ::prism::log_message(::prism::LogLevel::Warn, __VA_ARGS__)
#define PRISM_LOG_ERROR(...) ::prism::log_message(::prism::LogLevel::Error, __VA_ARGS__)

} // namespace prism
