#ifndef MISC_LOGGER_H_
#define MISC_LOGGER_H_

#include <string_view>

namespace s21::log {
// info() only exists in debug builds — its only entry point (LOG_INFO)
#ifndef NDEBUG
void info(std::string_view ns, std::string_view text);
#endif

// warn() and err() are always available. Errors don't disappear
void warn(std::string_view ns, std::string_view text);
void err(std::string_view ns, std::string_view text);
}  // namespace s21::log

#ifdef NDEBUG
#define LOG_INFO(ns, text) ((void)0)
#else
#define LOG_INFO(ns, text) ::s21::log::info((ns), (text))
#endif

#define LOG_WARN(ns, text) ::s21::log::warn((ns), (text))
#define LOG_ERR(ns, text) ::s21::log::err((ns), (text))

#endif
