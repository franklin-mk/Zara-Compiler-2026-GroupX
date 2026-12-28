#ifndef SYMBOLTABLE_HPP
#define SYMBOLTABLE_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Analyzer/SemanticTypes.hpp"

struct SymbolTable {
  // --- Lexeme intern table (used by Lexer & SymbolTableTest) ---
  [[nodiscard]] size_t add(std::string_view str);
  [[nodiscard]] bool update(std::string_view oldStr, std::string_view newStr);
  [[nodiscard]] bool exists(std::string_view str) const;
  [[nodiscard]] const std::string &operator[](size_t index) const;

  // --- Typed, scoped symbol table (used by SemanticContext) ---
  void clearScopes();
  void pushScope();
  void popScope();
  [[nodiscard]] bool declare(const zara::semantic::SymbolInfo &symbol);
  [[nodiscard]] zara::semantic::SymbolInfo *
  lookupLocal(const std::string &name);
  [[nodiscard]] zara::semantic::SymbolInfo *lookup(const std::string &name);

private:
  struct Scope {
    std::unordered_map<std::string, zara::semantic::SymbolInfo> symbols;
  };

  std::vector<std::string> lexemes;
  std::vector<Scope> scopes_;
};

#endif // SYMBOLTABLE_HPP
