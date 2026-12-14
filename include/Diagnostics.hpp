#ifndef DIAGNOSTICS_HPP
#define DIAGNOSTICS_HPP

#include <cstddef>
#include <format>
#include <print>
#include <string>
#include <string_view>

namespace zara::diagnostics {

inline constexpr std::string_view kAnsiRed = "\033[31m";
inline constexpr std::string_view kAnsiReset = "\033[0m";

[[nodiscard]] inline std::string formatDiagnostic(size_t line, size_t column,
                                                  std::string_view message) {
  return std::format("At line {}, column {}: {}", line, column, message);
}

inline void printError(size_t line, size_t column, std::string_view message) {
  std::println(stderr, "{}{}{}", kAnsiRed,
               formatDiagnostic(line, column, message), kAnsiReset);
}

} // namespace zara::diagnostics

#endif // DIAGNOSTICS_HPP
