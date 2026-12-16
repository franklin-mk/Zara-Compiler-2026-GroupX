#ifndef SEMANTIC_ANALYZER_HPP
#define SEMANTIC_ANALYZER_HPP

#include <cstddef>
#include <memory>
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
  InitializerList,
  Bool,
  Void,
  Class,
  Unknown,
};

struct Type {
  TypeKind kind{TypeKind::Unknown};
  std::string className;
  // Element type for arrays, stacks, and initializer lists. A missing element
  // means "not known from the AST", not a distinct language type.
  std::shared_ptr<const Type> elementType;

  [[nodiscard]] static Type Int() { return Type{TypeKind::Int, {}, nullptr}; }
  [[nodiscard]] static Type Float() { return Type{TypeKind::Float, {}, nullptr}; }
  [[nodiscard]] static Type String() {
    return Type{TypeKind::String, {}, nullptr};
  }
  [[nodiscard]] static Type Bool() { return Type{TypeKind::Bool, {}, nullptr}; }
  [[nodiscard]] static Type Void() { return Type{TypeKind::Void, {}, nullptr}; }
  [[nodiscard]] static Type Unknown() {
    return Type{TypeKind::Unknown, {}, nullptr};
  }

  [[nodiscard]] static Type Array(Type element = Type::Unknown()) {
    return Type{TypeKind::Array, {},
                element.isUnknown() ? nullptr : std::make_shared<Type>(element)};
  }
  [[nodiscard]] static Type Stack(Type element = Type::Unknown()) {
    return Type{TypeKind::Stack, {},
                element.isUnknown() ? nullptr : std::make_shared<Type>(element)};
  }
  [[nodiscard]] static Type InitializerList(Type element = Type::Unknown()) {
    return Type{TypeKind::InitializerList, {},
                element.isUnknown() ? nullptr : std::make_shared<Type>(element)};
  }
  [[nodiscard]] static Type Class(std::string name) {
    return Type{TypeKind::Class, std::move(name), nullptr};
  }

  [[nodiscard]] bool isNumeric() const {
    return kind == TypeKind::Int || kind == TypeKind::Float;
  }
  [[nodiscard]] bool isCollection() const {
    return kind == TypeKind::Array || kind == TypeKind::Stack;
  }
  [[nodiscard]] bool isUnknown() const { return kind == TypeKind::Unknown; }
  [[nodiscard]] Type element() const {
    return elementType ? *elementType : Type::Unknown();
  }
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

struct ClassInfo {
  std::string name;
  std::optional<std::string> baseClass;
  std::unordered_map<std::string, SymbolInfo> fields;
  std::unordered_map<std::string, SymbolInfo> methods;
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
  std::unordered_map<std::string, ClassInfo> classes_;
  std::vector<SemanticError> errors_;
  std::optional<Type> currentReturnType_;
  std::optional<std::string> currentFunctionName_;
  bool currentFunctionHasReturn_{false};
  int loopDepth_{0};
  bool inClassMethod_{false};
  std::string currentClassName_;

  void pushScope();
  void popScope();
  [[nodiscard]] SymbolInfo *lookupLocal(const std::string &name);
  [[nodiscard]] SymbolInfo *lookup(const std::string &name);
  [[nodiscard]] bool declare(const SymbolInfo &symbol);

  void report(size_t line, size_t column, std::string_view message);
  void predeclareDeclarations(const zara::ast::Program &program);
  void validateClassHierarchy();
  [[nodiscard]] Type resolveTypeName(std::string_view name, size_t line,
                                     size_t column);
  [[nodiscard]] const ClassInfo *findClass(const std::string &name) const;
  [[nodiscard]] const SymbolInfo *
  findClassMember(const std::string &className, const std::string &memberName,
                  bool methods, std::string *definingClass = nullptr) const;

  void checkCondition(const Type &condition, std::string_view constructName,
                      size_t line, size_t column);
  void analyzeBranch(const zara::ast::StmtPtr &branch);
  void analyzeStatement(const zara::ast::Stmt &stmt);
  void analyzeBlock(const zara::ast::BlockStmt &block, bool createScope = true);
  void analyzeVarDecl(const zara::ast::VarDeclStmt &decl);
  void analyzeFunctionDecl(const zara::ast::FunctionDeclStmt &decl,
                           bool isMethod = false);
  void analyzeClassDecl(const zara::ast::ClassDeclStmt &decl);

  Type analyzeExpr(const zara::ast::Expr &expr);
  Type analyzeCall(const std::string &calleeName, const SymbolInfo &function,
                   const std::vector<zara::ast::ExprPtr> &arguments,
                   size_t line, size_t column);
  [[nodiscard]] bool isAssignable(const Type &target, const Type &source) const;
  [[nodiscard]] bool sameType(const Type &a, const Type &b) const;
  [[nodiscard]] bool isClassAssignable(const Type &target,
                                       const Type &source) const;
};

} // namespace zara::semantic

#endif // SEMANTIC_ANALYZER_HPP
