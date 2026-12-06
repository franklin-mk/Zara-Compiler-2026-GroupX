#ifndef SYMBOLTABLE_HPP
#define SYMBOLTABLE_HPP

#include "LexemeToSymbolTable.hpp"
#include "TokenType.hpp"

#include <string>
#include <vector>
struct SymbolTable {
  [[nodiscard]] size_t add(const std::string str);
  [[nodiscard]] bool update(const std::string oldStr, const std::string newStr);
  [[nodiscard]] bool exists(const std::string str) const;
  [[nodiscard]] std::string operator[](const size_t index) const;

private:
  std::vector<std::string> lexemes;
};

#endif // SYMBOLTABLE_HPP
