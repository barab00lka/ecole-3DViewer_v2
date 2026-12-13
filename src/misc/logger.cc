#include "logger.h"

#include <iostream>
#include <mutex>
#include <string_view>

namespace s21::log {

namespace {

std::mutex& log_mutex() {
  static std::mutex m;
  return m;
}

void emit(std::ostream& os, std::string_view level, std::string_view ns,
          std::string_view text) {
  std::lock_guard<std::mutex> lock(log_mutex());
  os << '[' << level << "][" << ns << "] " << text << '\n';
  os.flush();
}

}  // namespace

void info(std::string_view ns, std::string_view text) {
  emit(std::cout, "INFO", ns, text);
}

void warn(std::string_view ns, std::string_view text) {
  emit(std::cerr, "WARN", ns, text);
}

void err(std::string_view ns, std::string_view text) {
  emit(std::cerr, "ERR ", ns, text);
}

}  // namespace s21::log
