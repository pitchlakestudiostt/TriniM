// Tiny structured logger. One JSON-ish line per event; swap for a real logger when the
// server has a logging config to honour.
#pragma once

#include <iostream>
#include <string_view>
#include <chrono>
#include <iomanip>
#include <sstream>

namespace trinim::log {

inline std::string timestamp() {
  using namespace std::chrono;
  const auto now = system_clock::now();
  const auto secs = time_point_cast<seconds>(now);
  const auto ms = duration_cast<milliseconds>(now - secs).count();
  const auto t = system_clock::to_time_t(now);
  std::tm tm{};
#ifdef _WIN32
  gmtime_s(&tm, &t);
#else
  gmtime_r(&t, &tm);
#endif
  std::ostringstream o;
  o << std::put_time(&tm, "%FT%T") << '.' << std::setw(3) << std::setfill('0') << ms << 'Z';
  return o.str();
}

inline void emit(std::string_view level, std::string_view msg) {
  std::cout << timestamp() << ' ' << level << "  " << msg << '\n';
}

inline void info(std::string_view msg)  { emit("info ", msg); }
inline void warn(std::string_view msg)  { emit("warn ", msg); }
inline void error_(std::string_view m)  { emit("error", m); }

}  // namespace trinim::log
