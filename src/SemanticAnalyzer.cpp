#include "SemanticAnalyzer.hpp"

#include <algorithm>
#include <format>
#include <type_traits>
#include <unordered_set>

#include "Diagnostics.hpp"

namespace zara::semantic {

std::string typeToString(const Type &type) {
  switch (type.kind) {
  case TypeKind::Int:
    return "int";
  case TypeKind::Float:
    return "float";
  case TypeKind::String:
    return "string";
  case TypeKind::Array:
    return type.elementType ? std::format("array<{}>",
                                          typeToString(*type.elementType))
                            : "array";
  case TypeKind::Stack:
    return type.elementType ? std::format("stack<{}>",
                                          typeToString(*type.elementType))
                            : "stack";
  case TypeKind::InitializerList:
    return type.elementType ? std::format("initializer-list<{}>",
                                          typeToString(*type.elementType))
                            : "initializer-list";
  case TypeKind::Bool:
    return "bool";
  case TypeKind::Void:
    return "void";
  case TypeKind::Class:
    return type.className.empty() ? "class" : type.className;
  case TypeKind::Unknown:
    return "unknown";
  }
  return "unknown";
}

Type typeFromName(std::string_view name) {
  if (name == "int") return Type::Int();
  if (name == "float") return Type::Float();
  if (name == "string") return Type::String();
  if (name == "array") return Type::Array();
  if (name == "stack") return Type::Stack();
  if (name == "void") return Type::Void();
  if (name == "bool") return Type::Bool();
  return Type::Class(std::string(name));
}

void SemanticAnalyzer::pushScope() { scopes_.emplace_back(); }

void SemanticAnalyzer::popScope() {
  if (!scopes_.empty()) scopes_.pop_back();
}

SymbolInfo *SemanticAnalyzer::lookupLocal(const std::string &name) {
  if (scopes_.empty()) return nullptr;
  auto &scope = scopes_.back().symbols;
  auto it = scope.find(name);
  if (it == scope.end()) return nullptr;
  return &it->second;
}

SymbolInfo *SemanticAnalyzer::lookup(const std::string &name) {
  for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
    auto found = it->symbols.find(name);
    if (found != it->symbols.end()) return &found->second;
  }
  return nullptr;
}

bool SemanticAnalyzer::declare(const SymbolInfo &symbol) {
  if (scopes_.empty()) pushScope();
  auto &scope = scopes_.back().symbols;
  if (scope.contains(symbol.name)) return false;
  scope.emplace(symbol.name, symbol);
  return true;
}

void SemanticAnalyzer::report(size_t line, size_t column,
                              std::string_view message) {
  errors_.push_back(SemanticError{line, column, std::string(message)});
  zara::diagnostics::printError(line, column, message);
}

Type SemanticAnalyzer::resolveTypeName(std::string_view name, size_t line,
                                        size_t column) {
  if (name == "int" || name == "float" || name == "string" ||
      name == "array" || name == "stack" || name == "void" ||
      name == "bool") {
    return typeFromName(name);
  }
  const std::string typeName(name);
  if (classes_.contains(typeName)) return Type::Class(typeName);
  report(line, column, std::format("Unknown type '{}'.", typeName));
  return Type::Unknown();
}

void SemanticAnalyzer::predeclareDeclarations(
    const zara::ast::Program &program) {
  using zara::ast::ClassDeclStmt;
  using zara::ast::FunctionDeclStmt;

  // Classes first so function signatures can refer to them.
  for (const auto &stmtPtr : program.statements) {
    if (!stmtPtr) continue;
    if (const auto *cls = std::get_if<ClassDeclStmt>(&stmtPtr->node)) {
      ClassInfo info;
      info.name = cls->name;
      info.baseClass = cls->baseClass;
      info.line = stmtPtr->line;
      info.column = stmtPtr->column;
      for (const auto &field : cls->fields) {
        SymbolInfo symbol;
        symbol.name = field.name;
        symbol.type = typeFromName(field.typeName);
        symbol.line = field.line;
        symbol.column = field.column;
        if (!info.fields.emplace(field.name, symbol).second) {
          report(field.line, field.column,
                 std::format("Redeclaration of field '{}' in class '{}'.",
                             field.name, cls->name));
        }
      }
      for (const auto &method : cls->methods) {
        SymbolInfo symbol;
        symbol.name = method.name;
        symbol.type = method.returnType ? typeFromName(*method.returnType)
                                        : Type::Void();
        symbol.isFunction = true;
        symbol.line = method.line;
        symbol.column = method.column;
        for (const auto &parameter : method.parameters) {
          symbol.paramTypes.push_back(typeFromName(parameter.typeName));
        }
        if (!info.methods.emplace(method.name, symbol).second) {
          report(method.line, method.column,
                 std::format("Redeclaration of method '{}' in class '{}'.",
                             method.name, cls->name));
        }
      }
      if (!classes_.emplace(cls->name, std::move(info)).second) {
        report(stmtPtr->line, stmtPtr->column,
               std::format("Redeclaration of class '{}'.", cls->name));
      }
    }
  }

  // Top-level functions are visible before their declarations are analyzed.
  for (const auto &stmtPtr : program.statements) {
    if (!stmtPtr) continue;
    if (const auto *fn = std::get_if<FunctionDeclStmt>(&stmtPtr->node)) {
      SymbolInfo symbol;
      symbol.name = fn->name;
      symbol.type = fn->returnType
                        ? resolveTypeName(*fn->returnType, fn->line, fn->column)
                        : Type::Void();
      symbol.isFunction = true;
      symbol.line = fn->line;
      symbol.column = fn->column;
      for (const auto &parameter : fn->parameters) {
        symbol.paramTypes.push_back(
            resolveTypeName(parameter.typeName, parameter.line,
                            parameter.column));
      }
      if (!declare(symbol)) {
        report(fn->line, fn->column,
               std::format("Redeclaration of function '{}' in the same scope.",
                           fn->name));
      }
    }
  }
}

void SemanticAnalyzer::validateClassHierarchy() {
  for (const auto &[name, info] : classes_) {
    if (!info.baseClass) continue;
    if (!classes_.contains(*info.baseClass)) {
      report(info.line, info.column,
             std::format("Class '{}' extends unknown class '{}'.", name,
                         *info.baseClass));
    }
    if (*info.baseClass == name) {
      report(info.line, info.column,
             std::format("Class '{}' cannot extend itself.", name));
    }
  }
}

const ClassInfo *SemanticAnalyzer::findClass(const std::string &name) const {
  auto it = classes_.find(name);
  return it == classes_.end() ? nullptr : &it->second;
}

const SymbolInfo *
SemanticAnalyzer::findClassMember(const std::string &className,
                                  const std::string &memberName, bool methods,
                                  std::string *definingClass) const {
  std::unordered_set<std::string> visited;
  std::string current = className;
  while (!current.empty() && visited.insert(current).second) {
    const ClassInfo *info = findClass(current);
    if (!info) break;
    const auto &members = methods ? info->methods : info->fields;
    auto it = members.find(memberName);
    if (it != members.end()) {
      if (definingClass) *definingClass = current;
      return &it->second;
    }
    if (!info->baseClass) break;
    current = *info->baseClass;
  }
  return nullptr;
}

bool SemanticAnalyzer::sameType(const Type &a, const Type &b) const {
  if (a.kind != b.kind) return false;
  if (a.kind == TypeKind::Class) return a.className == b.className;
  if (a.kind == TypeKind::Array || a.kind == TypeKind::Stack ||
      a.kind == TypeKind::InitializerList) {
    if (!a.elementType || !b.elementType) return true;
    return sameType(*a.elementType, *b.elementType);
  }
  return true;
}

bool SemanticAnalyzer::isClassAssignable(const Type &target,
                                         const Type &source) const {
  if (target.kind != TypeKind::Class || source.kind != TypeKind::Class)
    return false;
  std::unordered_set<std::string> visited;
  std::string current = source.className;
  while (!current.empty() && visited.insert(current).second) {
    if (current == target.className) return true;
    const ClassInfo *info = findClass(current);
    if (!info || !info->baseClass) break;
    current = *info->baseClass;
  }
  return false;
}

bool SemanticAnalyzer::isAssignable(const Type &target,
                                    const Type &source) const {
  if (target.isUnknown() || source.isUnknown()) return true;
  if (sameType(target, source)) return true;
  if (target.kind == TypeKind::Float && source.kind == TypeKind::Int)
    return true;
  if (isClassAssignable(target, source)) return true;
  if (target.isCollection() && source.kind == TypeKind::InitializerList) {
    Type targetElement = target.element();
    Type sourceElement = source.element();
    return isAssignable(targetElement, sourceElement);
  }
  return false;
}

void SemanticAnalyzer::checkCondition(const Type &condition,
                                      std::string_view constructName,
                                      size_t line, size_t column) {
  if (condition.isUnknown()) return;
  if (condition.kind != TypeKind::Bool && condition.kind != TypeKind::Int) {
    report(line, column,
           std::format("{} condition must be boolean or integer, got '{}'.",
                       constructName, typeToString(condition)));
  }
}

void SemanticAnalyzer::analyzeBranch(const zara::ast::StmtPtr &branch) {
  if (!branch) return;
  if (std::holds_alternative<zara::ast::BlockStmt>(branch->node)) {
    analyzeStatement(*branch);
    return;
  }
  // A single declaration in an unbraced branch must not escape the branch.
  pushScope();
  analyzeStatement(*branch);
  popScope();
}

void SemanticAnalyzer::analyze(const zara::ast::Program &program) {
  errors_.clear();
  scopes_.clear();
  classes_.clear();
  currentReturnType_.reset();
  currentFunctionName_.reset();
  currentFunctionHasReturn_ = false;
  loopDepth_ = 0;
  inClassMethod_ = false;
  currentClassName_.clear();

  pushScope(); // global scope
  predeclareDeclarations(program);
  validateClassHierarchy();

  for (const auto &stmtPtr : program.statements) {
    if (stmtPtr) analyzeStatement(*stmtPtr);
  }

  popScope();
}

void SemanticAnalyzer::analyzeStatement(const zara::ast::Stmt &stmt) {
  std::visit(
      [&](const auto &node) {
        using T = std::decay_t<decltype(node)>;
        if constexpr (std::is_same_v<T, zara::ast::ExprStmt>) {
          if (node.expression) (void)analyzeExpr(*node.expression);
        } else if constexpr (std::is_same_v<T, zara::ast::VarDeclStmt>) {
          analyzeVarDecl(node);
        } else if constexpr (std::is_same_v<T, zara::ast::BlockStmt>) {
          analyzeBlock(node, true);
        } else if constexpr (std::is_same_v<T, zara::ast::IfStmt>) {
          if (node.condition) {
            Type condition = analyzeExpr(*node.condition);
            checkCondition(condition, "If", node.condition->line,
                           node.condition->column);
          }
          analyzeBranch(node.thenBranch);
          analyzeBranch(node.elseBranch);
        } else if constexpr (std::is_same_v<T, zara::ast::WhileStmt>) {
          if (node.condition) {
            Type condition = analyzeExpr(*node.condition);
            checkCondition(condition, "While", node.condition->line,
                           node.condition->column);
          }
          ++loopDepth_;
          analyzeBranch(node.body);
          --loopDepth_;
        } else if constexpr (std::is_same_v<T, zara::ast::DoWhileStmt>) {
          ++loopDepth_;
          analyzeBranch(node.body);
          --loopDepth_;
          if (node.condition) {
            Type condition = analyzeExpr(*node.condition);
            checkCondition(condition, "Do-while", node.condition->line,
                           node.condition->column);
          }
        } else if constexpr (std::is_same_v<T, zara::ast::ForStmt>) {
          pushScope();
          if (node.initializer) analyzeStatement(*node.initializer);
          if (node.condition) {
            Type condition = analyzeExpr(*node.condition);
            checkCondition(condition, "For", node.condition->line,
                           node.condition->column);
          }
          if (node.update) (void)analyzeExpr(*node.update);
          ++loopDepth_;
          analyzeBranch(node.body);
          --loopDepth_;
          popScope();
        } else if constexpr (std::is_same_v<T, zara::ast::ReturnStmt>) {
          if (!currentReturnType_) {
            report(stmt.line, stmt.column,
                   "Return statement used outside of a function.");
            if (node.value) (void)analyzeExpr(*node.value);
            return;
          }
          currentFunctionHasReturn_ = true;
          if (!node.value) {
            if (currentReturnType_->kind != TypeKind::Void &&
                !currentReturnType_->isUnknown()) {
              report(stmt.line, stmt.column,
                     std::format(
                         "Non-void function '{}' must return a value of type '{}'.",
                         currentFunctionName_.value_or("function"),
                         typeToString(*currentReturnType_)));
            }
            return;
          }
          Type returned = analyzeExpr(*node.value);
          if (returned.isUnknown()) return;
          if (currentReturnType_->kind == TypeKind::Void) {
            report(node.value->line, node.value->column,
                   std::format("Void function '{}' cannot return a value of type '{}'.",
                               currentFunctionName_.value_or("function"),
                               typeToString(returned)));
          } else if (!isAssignable(*currentReturnType_, returned)) {
            report(node.value->line, node.value->column,
                   std::format("Return type mismatch: expected '{}', got '{}'.",
                               typeToString(*currentReturnType_),
                               typeToString(returned)));
          }
        } else if constexpr (std::is_same_v<T, zara::ast::FunctionDeclStmt>) {
          analyzeFunctionDecl(node, false);
        } else if constexpr (std::is_same_v<T, zara::ast::ClassDeclStmt>) {
          analyzeClassDecl(node);
        }
      },
      stmt.node);
}

void SemanticAnalyzer::analyzeBlock(const zara::ast::BlockStmt &block,
                                    bool createScope) {
  if (createScope) pushScope();
  for (const auto &statement : block.statements) {
    if (statement) analyzeStatement(*statement);
  }
  if (createScope) popScope();
}

void SemanticAnalyzer::analyzeVarDecl(const zara::ast::VarDeclStmt &decl) {
  Type declaredType = resolveTypeName(decl.typeName, decl.line, decl.column);
  Type initializerType = Type::Unknown();
  if (decl.initializer) {
    initializerType = analyzeExpr(*decl.initializer);
    // The AST has no generic syntax; infer the element type from an
    // initializer list (or from another typed collection expression).
    if (declaredType.isCollection() && !declaredType.elementType) {
      if (initializerType.kind == TypeKind::InitializerList ||
          initializerType.isCollection()) {
        declaredType = declaredType.kind == TypeKind::Array
                           ? Type::Array(initializerType.element())
                           : Type::Stack(initializerType.element());
      }
    }
    if (!isAssignable(declaredType, initializerType)) {
      report(decl.line, decl.column,
             std::format("Cannot initialize '{}' of type '{}' with value of type '{}'.",
                         decl.name, typeToString(declaredType),
                         typeToString(initializerType)));
    }
  }

  if (declaredType.kind == TypeKind::Void) {
    report(decl.line, decl.column,
           std::format("Variable '{}' cannot have type 'void'.", decl.name));
    declaredType = Type::Unknown();
  }

  SymbolInfo symbol;
  symbol.name = decl.name;
  symbol.type = declaredType;
  symbol.line = decl.line;
  symbol.column = decl.column;
  if (!declare(symbol)) {
    report(decl.line, decl.column,
           std::format("Redeclaration of '{}' in the same scope.", decl.name));
  }
}

void SemanticAnalyzer::analyzeFunctionDecl(
    const zara::ast::FunctionDeclStmt &decl, bool isMethod) {
  Type returnType =
      decl.returnType ? resolveTypeName(*decl.returnType, decl.line, decl.column)
                      : Type::Void();

  if (isMethod) {
    SymbolInfo symbol;
    symbol.name = decl.name;
    symbol.type = returnType;
    symbol.isFunction = true;
    symbol.line = decl.line;
    symbol.column = decl.column;
    for (const auto &parameter : decl.parameters) {
      symbol.paramTypes.push_back(resolveTypeName(
          parameter.typeName, parameter.line, parameter.column));
    }
    if (!declare(symbol)) {
      report(decl.line, decl.column,
             std::format("Redeclaration of method '{}' in the same scope.",
                         decl.name));
    }
  } else if (!lookupLocal(decl.name)) {
    SymbolInfo symbol;
    symbol.name = decl.name;
    symbol.type = returnType;
    symbol.isFunction = true;
    symbol.line = decl.line;
    symbol.column = decl.column;
    for (const auto &parameter : decl.parameters) {
      symbol.paramTypes.push_back(resolveTypeName(
          parameter.typeName, parameter.line, parameter.column));
    }
    (void)declare(symbol);
  }

  pushScope();
  auto previousReturnType = currentReturnType_;
  auto previousFunctionName = currentFunctionName_;
  const bool previousHasReturn = currentFunctionHasReturn_;
  currentReturnType_ = returnType;
  currentFunctionName_ = decl.name;
  currentFunctionHasReturn_ = false;

  for (const auto &parameter : decl.parameters) {
    SymbolInfo symbol;
    symbol.name = parameter.name;
    symbol.type =
        resolveTypeName(parameter.typeName, parameter.line, parameter.column);
    symbol.line = parameter.line;
    symbol.column = parameter.column;
    if (!declare(symbol)) {
      report(parameter.line, parameter.column,
             std::format("Duplicate parameter '{}' in function '{}'.",
                         parameter.name, decl.name));
    }
  }

  analyzeBlock(decl.body, false);

  if (returnType.kind != TypeKind::Void && !returnType.isUnknown() &&
      !currentFunctionHasReturn_) {
    report(decl.line, decl.column,
           std::format("Non-void function '{}' has no return statement.",
                       decl.name));
  }

  currentReturnType_ = previousReturnType;
  currentFunctionName_ = previousFunctionName;
  currentFunctionHasReturn_ = previousHasReturn;
  popScope();
}

void SemanticAnalyzer::analyzeClassDecl(
    const zara::ast::ClassDeclStmt &decl) {
  pushScope();
  const bool previousInClassMethod = inClassMethod_;
  const std::string previousClassName = currentClassName_;
  currentClassName_ = decl.name;

  // Fields start with the enclosing class scope so methods can resolve both
  // `this.field` and unqualified field references.
  inClassMethod_ = false;
  for (const auto &field : decl.fields) analyzeVarDecl(field);

  inClassMethod_ = true;
  for (const auto &method : decl.methods) analyzeFunctionDecl(method, true);

  inClassMethod_ = previousInClassMethod;
  currentClassName_ = previousClassName;
  popScope();
}

Type SemanticAnalyzer::analyzeCall(
    const std::string &calleeName, const SymbolInfo &function,
    const std::vector<zara::ast::ExprPtr> &arguments, size_t line,
    size_t column) {
  if (function.paramTypes.size() != arguments.size()) {
    report(line, column,
           std::format("Function '{}' expects {} argument(s), got {}.",
                       calleeName, function.paramTypes.size(),
                       arguments.size()));
  }
  const size_t checkedCount =
      std::min(function.paramTypes.size(), arguments.size());
  for (size_t i = 0; i < checkedCount; ++i) {
    if (!arguments[i]) continue;
    Type argumentType = analyzeExpr(*arguments[i]);
    if (!isAssignable(function.paramTypes[i], argumentType)) {
      report(arguments[i]->line, arguments[i]->column,
             std::format("Argument {} of '{}' expects '{}', got '{}'.", i + 1,
                         calleeName, typeToString(function.paramTypes[i]),
                         typeToString(argumentType)));
    }
  }
  for (size_t i = checkedCount; i < arguments.size(); ++i) {
    if (arguments[i]) (void)analyzeExpr(*arguments[i]);
  }
  return function.type;
}

Type SemanticAnalyzer::analyzeExpr(const zara::ast::Expr &expr) {
  return std::visit(
      [&](const auto &node) -> Type {
        using T = std::decay_t<decltype(node)>;
        if constexpr (std::is_same_v<T, zara::ast::LiteralExpr>) {
          switch (node.kind) {
          case zara::ast::LiteralKind::INT:
            return Type::Int();
          case zara::ast::LiteralKind::FLOAT:
            return Type::Float();
          case zara::ast::LiteralKind::STRING:
            return Type::String();
          }
          return Type::Unknown();
        } else if constexpr (std::is_same_v<T, zara::ast::IdentifierExpr>) {
          SymbolInfo *symbol = lookup(node.name);
          if (!symbol) {
            report(expr.line, expr.column,
                   std::format("Undeclared identifier '{}'.", node.name));
            return Type::Unknown();
          }
          return symbol->type;
        } else if constexpr (std::is_same_v<T, zara::ast::ThisExpr>) {
          if (!inClassMethod_ || currentClassName_.empty()) {
            report(expr.line, expr.column,
                   "'this' used outside of a class method.");
            return Type::Unknown();
          }
          return Type::Class(currentClassName_);
        } else if constexpr (std::is_same_v<T, zara::ast::UnaryExpr>) {
          Type operand =
              node.operand ? analyzeExpr(*node.operand) : Type::Unknown();
          if (operand.isUnknown()) return Type::Unknown();
          if (!operand.isNumeric()) {
            report(expr.line, expr.column,
                   std::format("Unary '{}' requires numeric operand, got '{}'.",
                               zara::ast::operatorToString(node.operatorType),
                               typeToString(operand)));
            return Type::Unknown();
          }
          return operand;
        } else if constexpr (std::is_same_v<T, zara::ast::BinaryExpr>) {
          Type left = node.left ? analyzeExpr(*node.left) : Type::Unknown();
          Type right = node.right ? analyzeExpr(*node.right) : Type::Unknown();
          if (left.isUnknown() || right.isUnknown()) {
            if (node.operatorType == zara::ast::OperatorType::GREATERTHAN ||
                node.operatorType == zara::ast::OperatorType::EQUAL) {
              return Type::Bool();
            }
            return Type::Unknown();
          }
          using Op = zara::ast::OperatorType;
          if (node.operatorType == Op::ADD ||
              node.operatorType == Op::SUBTRACT ||
              node.operatorType == Op::MULTIPLY ||
              node.operatorType == Op::DIVIDE) {
            if (!left.isNumeric() || !right.isNumeric()) {
              report(expr.line, expr.column,
                     std::format(
                         "Operator '{}' requires numeric operands, got '{}' and '{}'.",
                         zara::ast::operatorToString(node.operatorType),
                         typeToString(left), typeToString(right)));
              return Type::Unknown();
            }
            if (left.kind == TypeKind::Float || right.kind == TypeKind::Float)
              return Type::Float();
            return Type::Int();
          }
          if (node.operatorType == Op::GREATERTHAN) {
            if (!left.isNumeric() || !right.isNumeric()) {
              report(expr.line, expr.column,
                     std::format(
                         "Operator '>' requires numeric operands, got '{}' and '{}'.",
                         typeToString(left), typeToString(right)));
            }
            return Type::Bool();
          }
          if (node.operatorType == Op::EQUAL) {
            const bool comparable =
                (left.isNumeric() && right.isNumeric()) || sameType(left, right);
            if (!comparable) {
              report(expr.line, expr.column,
                     std::format("Operator '==' cannot compare '{}' and '{}'.",
                                 typeToString(left), typeToString(right)));
            }
            return Type::Bool();
          }
          return Type::Unknown();
        } else if constexpr (std::is_same_v<T, zara::ast::AssignExpr>) {
          if (!node.target) {
            if (node.value) (void)analyzeExpr(*node.value);
            return Type::Unknown();
          }
          Type targetType = analyzeExpr(*node.target);
          Type valueType =
              node.value ? analyzeExpr(*node.value) : Type::Unknown();
          const bool isIdentifier =
              std::holds_alternative<zara::ast::IdentifierExpr>(
                  node.target->node);
          if (isIdentifier) {
            const auto &name =
                std::get<zara::ast::IdentifierExpr>(node.target->node).name;
            SymbolInfo *symbol = lookup(name);
            if (symbol && (symbol->isFunction || symbol->isClass)) {
              report(node.target->line, node.target->column,
                     std::format("Cannot assign to non-variable '{}'.", name));
            }
          }
          const bool lvalue =
              isIdentifier ||
              std::holds_alternative<zara::ast::MemberAccessExpr>(
                  node.target->node) ||
              std::holds_alternative<zara::ast::IndexExpr>(node.target->node);
          if (!lvalue) report(expr.line, expr.column, "Invalid assignment target.");
          if (!targetType.isUnknown() && !valueType.isUnknown() &&
              !isAssignable(targetType, valueType)) {
            report(expr.line, expr.column,
                   std::format("Cannot assign '{}' to target of type '{}'.",
                               typeToString(valueType),
                               typeToString(targetType)));
          }
          return targetType;
        } else if constexpr (std::is_same_v<T, zara::ast::CallExpr>) {
          if (!node.callee) {
            for (const auto &argument : node.arguments) {
              if (argument) (void)analyzeExpr(*argument);
            }
            return Type::Unknown();
          }
          if (const auto *identifier =
                  std::get_if<zara::ast::IdentifierExpr>(&node.callee->node)) {
            SymbolInfo *symbol = lookup(identifier->name);
            if (!symbol) {
              report(expr.line, expr.column,
                     std::format("Call to undeclared function '{}'.",
                                 identifier->name));
              for (const auto &argument : node.arguments) {
                if (argument) (void)analyzeExpr(*argument);
              }
              return Type::Unknown();
            }
            if (!symbol->isFunction) {
              report(expr.line, expr.column,
                     std::format("'{}' is not a function.", identifier->name));
              for (const auto &argument : node.arguments) {
                if (argument) (void)analyzeExpr(*argument);
              }
              return Type::Unknown();
            }
            return analyzeCall(identifier->name, *symbol, node.arguments,
                               expr.line, expr.column);
          }
          if (const auto *member =
                  std::get_if<zara::ast::MemberAccessExpr>(&node.callee->node)) {
            Type objectType =
                member->object ? analyzeExpr(*member->object) : Type::Unknown();
            if (objectType.kind == TypeKind::Stack) {
              std::vector<Type> argumentTypes;
              argumentTypes.reserve(node.arguments.size());
              for (const auto &argument : node.arguments) {
                argumentTypes.push_back(argument ? analyzeExpr(*argument)
                                                 : Type::Unknown());
              }
              if (member->member == "push") {
                if (node.arguments.size() != 1) {
                  report(expr.line, expr.column,
                         std::format("Stack 'push' expects 1 argument(s), got {}.",
                                     node.arguments.size()));
                } else {
                  Type element = objectType.element();
                  if (!element.isUnknown() && !argumentTypes[0].isUnknown() &&
                      !isAssignable(element, argumentTypes[0])) {
                    report(expr.line, expr.column,
                           std::format("Cannot push '{}' onto stack of '{}'.",
                                       typeToString(argumentTypes[0]),
                                       typeToString(element)));
                  }
                }
                return Type::Void();
              }
              if (member->member == "pop" || member->member == "peek") {
                if (!node.arguments.empty()) {
                  report(expr.line, expr.column,
                         std::format("Stack '{}' expects no arguments.",
                                     member->member));
                }
                return objectType.element();
              }
              report(expr.line, expr.column,
                     std::format("Stack has no operation '{}'.", member->member));
              return Type::Unknown();
            }
            if (objectType.kind == TypeKind::Class) {
              const SymbolInfo *method = findClassMember(
                  objectType.className, member->member, true);
              if (!method) {
                const SymbolInfo *field = findClassMember(
                    objectType.className, member->member, false);
                if (field) {
                  report(expr.line, expr.column,
                         std::format("Field '{}' of class '{}' is not callable.",
                                     member->member, objectType.className));
                } else {
                  report(expr.line, expr.column,
                         std::format("Class '{}' has no method '{}'.",
                                     objectType.className, member->member));
                }
                for (const auto &argument : node.arguments) {
                  if (argument) (void)analyzeExpr(*argument);
                }
                return Type::Unknown();
              }
              return analyzeCall(member->member, *method, node.arguments,
                                 expr.line, expr.column);
            }
          }
          (void)analyzeExpr(*node.callee);
          for (const auto &argument : node.arguments) {
            if (argument) (void)analyzeExpr(*argument);
          }
          return Type::Unknown();
        } else if constexpr (std::is_same_v<T, zara::ast::MemberAccessExpr>) {
          Type objectType =
              node.object ? analyzeExpr(*node.object) : Type::Unknown();
          if (objectType.kind == TypeKind::Stack) {
            report(expr.line, expr.column,
                   std::format("Stack operation '{}' must be called.",
                               node.member));
            return Type::Unknown();
          }
          if (objectType.kind == TypeKind::Class) {
            const SymbolInfo *field =
                findClassMember(objectType.className, node.member, false);
            if (field) return field->type;
            if (findClassMember(objectType.className, node.member, true)) {
              report(expr.line, expr.column,
                     std::format("Method '{}' of class '{}' must be called.",
                                 node.member, objectType.className));
              return Type::Unknown();
            }
            report(expr.line, expr.column,
                   std::format("Class '{}' has no member '{}'.",
                               objectType.className, node.member));
            return Type::Unknown();
          }
          return Type::Unknown();
        } else if constexpr (std::is_same_v<T, zara::ast::IndexExpr>) {
          Type arrayType =
              node.array ? analyzeExpr(*node.array) : Type::Unknown();
          Type indexType =
              node.index ? analyzeExpr(*node.index) : Type::Unknown();
          if (!arrayType.isUnknown() && arrayType.kind != TypeKind::Array) {
            report(expr.line, expr.column,
                   std::format("Indexing requires an array, got '{}'.",
                               typeToString(arrayType)));
          }
          if (!indexType.isUnknown() && indexType.kind != TypeKind::Int) {
            report(node.index ? node.index->line : expr.line,
                   node.index ? node.index->column : expr.column,
                   std::format("Array index must be 'int', got '{}'.",
                               typeToString(indexType)));
          }
          return arrayType.kind == TypeKind::Array ? arrayType.element()
                                                   : Type::Unknown();
        } else if constexpr (std::is_same_v<T, zara::ast::NewExpr>) {
          for (const auto &argument : node.arguments) {
            if (argument) (void)analyzeExpr(*argument);
          }
          if (node.arraySize) {
            Type size = analyzeExpr(*node.arraySize);
            if (!size.isUnknown() && size.kind != TypeKind::Int) {
              report(node.arraySize->line, node.arraySize->column,
                     std::format("Array size must be 'int', got '{}'.",
                                 typeToString(size)));
            }
            Type element = resolveTypeName(node.typeName, expr.line, expr.column);
            if (element.isCollection()) element = Type::Unknown();
            return Type::Array(element);
          }
          Type result = resolveTypeName(node.typeName, expr.line, expr.column);
          if (result.kind == TypeKind::Class && !node.arguments.empty()) {
            report(expr.line, expr.column,
                   std::format("Class '{}' constructor does not accept arguments.",
                               result.className));
          }
          return result;
        } else if constexpr (std::is_same_v<T,
                                            zara::ast::InitializerListExpr>) {
          Type common = Type::Unknown();
          bool reportedMismatch = false;
          for (const auto &element : node.elements) {
            if (!element) continue;
            Type elementType = analyzeExpr(*element);
            if (common.isUnknown()) {
              common = elementType;
              continue;
            }
            if (sameType(common, elementType)) continue;
            if (common.isNumeric() && elementType.isNumeric()) {
              common = Type::Float();
              continue;
            }
            if (isAssignable(common, elementType)) continue;
            if (isAssignable(elementType, common)) {
              common = elementType;
              continue;
            }
            if (!reportedMismatch) {
              report(expr.line, expr.column,
                     "Initializer list elements have incompatible types.");
              reportedMismatch = true;
            }
            common = Type::Unknown();
          }
          return Type::InitializerList(common);
        }
        return Type::Unknown();
      },
      expr.node);
}

} // namespace zara::semantic
