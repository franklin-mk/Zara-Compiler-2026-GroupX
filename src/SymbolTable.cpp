#include "SymbolTable.hpp"

#include <algorithm>
#include <iterator>

size_t SymbolTable::add(std::string_view str) {
  auto iter = std::ranges::find(lexemes, str);
  if (iter == lexemes.end()) {
    lexemes.emplace_back(str);
    return lexemes.size() - 1;
  }
  return static_cast<size_t>(std::distance(lexemes.begin(), iter));
}

bool SymbolTable::update(std::string_view oldStr, std::string_view newStr) {
  auto iter = std::ranges::find(lexemes, oldStr);
  if (iter == lexemes.end()) {
    return false;
  }
  *iter = newStr;
  return true;
}

bool SymbolTable::exists(std::string_view str) const {
  return std::ranges::find(lexemes, str) != lexemes.end();
}

const std::string &SymbolTable::operator[](size_t index) const {
  return lexemes[index];
}
