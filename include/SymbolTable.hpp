#ifndef SYMBOLTABLE_HPP
#define SYMBOLTABLE_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

struct SymbolTable {
  [[nodiscard]] size_t add(std::string_view str);
  [[nodiscard]] bool update(std::string_view oldStr, std::string_view newStr);
  [[nodiscard]] bool exists(std::string_view str) const;
  [[nodiscard]] const std::string &operator[](size_t index) const;

private:
  std::vector<std::string> lexemes;
};

#endif // SYMBOLTABLE_HPP
