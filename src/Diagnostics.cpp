#include "Diagnostics.hpp"

#include <format>
#include <print>
#include <string>
#include <string_view>

namespace zara::diagnostics {

std::string formatDiagnostic(size_t line, size_t column, std::string_view message) {
  return std::format("At line {}, column {}: {}", line, column, message);
}

void printError(size_t line, size_t column, std::string_view message) {
  std::println(stderr, "{}{}{}", kAnsiRed, formatDiagnostic(line, column, message),
               kAnsiReset);
}

} // namespace zara::diagnostics
