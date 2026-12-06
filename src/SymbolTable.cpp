#include "SymbolTable.hpp"
#include <algorithm>

size_t SymbolTable::add(const std::string str) {
  auto iter = std::ranges::find(lexemes.begin(), lexemes.end(), str);
  // The str was not found
  if (iter == lexemes.end()) {
    lexemes.push_back(str);
    return lexemes.size() - 1;
  }
  return std::distance(lexemes.begin(), iter);
}

bool SymbolTable::update(const std::string oldStr, const std::string newStr) {
  auto iter = std::ranges::find(lexemes.begin(), lexemes.end(), oldStr);
  // The oldStr was not found and thus cant update it
  if (iter == lexemes.end()) {
    return false;
  }
  *iter = newStr;
  return true;
}

bool SymbolTable::exists(const std::string str) const {
  return std::ranges::find(lexemes.begin(), lexemes.end(), str) !=
         lexemes.end();
}

std::string SymbolTable::operator[](size_t index) const { return lexemes[index]; }
