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

void SymbolTable::clearScopes() { scopes_.clear(); }

void SymbolTable::pushScope() { scopes_.emplace_back(); }

void SymbolTable::popScope() {
  if (!scopes_.empty()) {
    scopes_.pop_back();
  }
}

bool SymbolTable::declare(const zara::semantic::SymbolInfo &symbol) {
  if (scopes_.empty()) {
    pushScope();
  }
  auto &scope = scopes_.back().symbols;
  if (scope.contains(symbol.name)) {
    return false;
  }
  scope.emplace(symbol.name, symbol);
  return true;
}

zara::semantic::SymbolInfo *SymbolTable::lookupLocal(const std::string &name) {
  if (scopes_.empty()) {
    return nullptr;
  }
  auto &scope = scopes_.back().symbols;
  auto it = scope.find(name);
  if (it == scope.end()) {
    return nullptr;
  }
  return &it->second;
}

zara::semantic::SymbolInfo *SymbolTable::lookup(const std::string &name) {
  for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
    auto found = it->symbols.find(name);
    if (found != it->symbols.end()) {
      return &found->second;
    }
  }
  return nullptr;
}
