#ifndef DIAGNOSTICS_HPP
#define DIAGNOSTICS_HPP

#include <cstddef>
#include <string>
#include <string_view>

namespace zara::diagnostics {

inline constexpr std::string_view kAnsiRed = "\033[31m";
inline constexpr std::string_view kAnsiReset = "\033[0m";

[[nodiscard]] std::string formatDiagnostic(size_t line, size_t column,
                                          std::string_view message);

void printError(size_t line, size_t column, std::string_view message);

} // namespace zara::diagnostics

#endif // DIAGNOSTICS_HPP
