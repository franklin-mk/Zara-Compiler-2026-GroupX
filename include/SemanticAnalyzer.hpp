#ifndef SEMANTIC_ANALYZER_HPP
#define SEMANTIC_ANALYZER_HPP

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Parser/AST.hpp"

namespace zara::semantic {

enum class TypeKind {
  Int,
  Float,
  String,
  Array,
  Stack,
  Bool,
  Void,
  Class,
  Unknown,
};

struct Type {
  TypeKind kind{TypeKind::Unknown};
  std::string className; // for class/object types

  [[nodiscard]] static Type Int() { return {TypeKind::Int, {}}; }
  [[nodiscard]] static Type Float() { return {TypeKind::Float, {}}; }
  [[nodiscard]] static Type String() { return {TypeKind::String, {}}; }
  [[nodiscard]] static Type Array() { return {TypeKind::Array, {}}; }
  [[nodiscard]] static Type Stack() { return {TypeKind::Stack, {}}; }
  [[nodiscard]] static Type Bool() { return {TypeKind::Bool, {}}; }
  [[nodiscard]] static Type Void() { return {TypeKind::Void, {}}; }
  [[nodiscard]] static Type Unknown() { return {TypeKind::Unknown, {}}; }
  [[nodiscard]] static Type Class(std::string name) {
    return {TypeKind::Class, std::move(name)};
  }

  [[nodiscard]] bool isNumeric() const {
    return kind == TypeKind::Int || kind == TypeKind::Float;
  }
  [[nodiscard]] bool isUnknown() const { return kind == TypeKind::Unknown; }
};

[[nodiscard]] std::string typeToString(const Type &type);
[[nodiscard]] Type typeFromName(std::string_view name);

struct SymbolInfo {
  std::string name;
  Type type;
  bool isFunction{false};
  bool isClass{false};
  std::vector<Type> paramTypes;
  size_t line{1};
  size_t column{1};
};

struct SemanticError {
  size_t line{1};
  size_t column{1};
  std::string message;
};

class SemanticAnalyzer {
public:
  void analyze(const zara::ast::Program &program);

  [[nodiscard]] bool hasErrors() const noexcept { return !errors_.empty(); }
  [[nodiscard]] const std::vector<SemanticError> &errors() const noexcept {
    return errors_;
  }

private:
  struct Scope {
    std::unordered_map<std::string, SymbolInfo> symbols;
  };

  std::vector<Scope> scopes_;
  std::vector<SemanticError> errors_;
  std::optional<Type> currentReturnType_;
  int loopDepth_{0};
  bool inClassMethod_{false};
  std::string currentClassName_;

  void pushScope();
  void popScope();
  [[nodiscard]] SymbolInfo *lookupLocal(const std::string &name);
  [[nodiscard]] SymbolInfo *lookup(const std::string &name);
  [[nodiscard]] bool declare(const SymbolInfo &symbol);

  void report(size_t line, size_t column, std::string_view message);

  void analyzeStatement(const zara::ast::Stmt &stmt);
  void analyzeBlock(const zara::ast::BlockStmt &block, bool createScope = true);
  void analyzeVarDecl(const zara::ast::VarDeclStmt &decl);
  void analyzeFunctionDecl(const zara::ast::FunctionDeclStmt &decl,
                           bool isMethod = false);
  void analyzeClassDecl(const zara::ast::ClassDeclStmt &decl);

  Type analyzeExpr(const zara::ast::Expr &expr);
  [[nodiscard]] bool isAssignable(const Type &target, const Type &source) const;
  [[nodiscard]] bool sameType(const Type &a, const Type &b) const;
};

} // namespace zara::semantic

#endif // SEMANTIC_ANALYZER_HPP
