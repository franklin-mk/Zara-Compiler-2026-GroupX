#include "SemanticAnalyzer.hpp"

#include <format>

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
    return "array";
  case TypeKind::Stack:
    return "stack";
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
  if (scope.contains(symbol.name)) {
    return false;
  }
  scope.emplace(symbol.name, symbol);
  return true;
}

void SemanticAnalyzer::report(size_t line, size_t column,
                              std::string_view message) {
  errors_.push_back(SemanticError{line, column, std::string(message)});
  zara::diagnostics::printError(line, column, message);
}

bool SemanticAnalyzer::sameType(const Type &a, const Type &b) const {
  if (a.kind != b.kind) return false;
  if (a.kind == TypeKind::Class) return a.className == b.className;
  return true;
}

bool SemanticAnalyzer::isAssignable(const Type &target,
                                    const Type &source) const {
  if (target.isUnknown() || source.isUnknown()) return true;
  if (sameType(target, source)) return true;
  // numeric widening int -> float
  if (target.kind == TypeKind::Float && source.kind == TypeKind::Int)
    return true;
  // Initializer lists are represented as generic array literals in the AST.
  // Allow them to initialize array/stack targets.
  if ((target.kind == TypeKind::Array || target.kind == TypeKind::Stack) &&
      (source.kind == TypeKind::Array || source.kind == TypeKind::Stack)) {
    return true;
  }
  return false;
}

void SemanticAnalyzer::analyze(const zara::ast::Program &program) {
  errors_.clear();
  scopes_.clear();
  currentReturnType_.reset();
  loopDepth_ = 0;
  inClassMethod_ = false;
  currentClassName_.clear();

  pushScope(); // global scope

  // Predeclare top-level classes and functions for forward references.
  for (const auto &stmtPtr : program.statements) {
    if (!stmtPtr) continue;
    if (const auto *fn =
            std::get_if<zara::ast::FunctionDeclStmt>(&stmtPtr->node)) {
      SymbolInfo sym;
      sym.name = fn->name;
      sym.type = fn->returnType ? typeFromName(*fn->returnType) : Type::Void();
      sym.isFunction = true;
      sym.line = fn->line;
      sym.column = fn->column;
      for (const auto &p : fn->parameters) {
        sym.paramTypes.push_back(typeFromName(p.typeName));
      }
      if (!declare(sym)) {
        report(fn->line, fn->column,
               std::format("Redeclaration of function '{}' in the same scope.",
                           fn->name));
      }
    } else if (const auto *cls =
                   std::get_if<zara::ast::ClassDeclStmt>(&stmtPtr->node)) {
      SymbolInfo sym;
      sym.name = cls->name;
      sym.type = Type::Class(cls->name);
      sym.isClass = true;
      sym.line = stmtPtr->line;
      sym.column = stmtPtr->column;
      if (!declare(sym)) {
        report(stmtPtr->line, stmtPtr->column,
               std::format("Redeclaration of class '{}' in the same scope.",
                           cls->name));
      }
    }
  }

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
          if (node.expression) analyzeExpr(*node.expression);
        } else if constexpr (std::is_same_v<T, zara::ast::VarDeclStmt>) {
          analyzeVarDecl(node);
        } else if constexpr (std::is_same_v<T, zara::ast::BlockStmt>) {
          analyzeBlock(node, true);
        } else if constexpr (std::is_same_v<T, zara::ast::IfStmt>) {
          if (node.condition) {
            Type cond = analyzeExpr(*node.condition);
            if (!cond.isUnknown() && cond.kind != TypeKind::Bool &&
                !cond.isNumeric()) {
              report(node.condition->line, node.condition->column,
                     std::format("If condition must be boolean or numeric, got '{}'.",
                                 typeToString(cond)));
            }
          }
          if (node.thenBranch) analyzeStatement(*node.thenBranch);
          if (node.elseBranch) analyzeStatement(*node.elseBranch);
        } else if constexpr (std::is_same_v<T, zara::ast::WhileStmt>) {
          if (node.condition) {
            Type cond = analyzeExpr(*node.condition);
            if (!cond.isUnknown() && cond.kind != TypeKind::Bool &&
                !cond.isNumeric()) {
              report(node.condition->line, node.condition->column,
                     std::format("While condition must be boolean or numeric, got '{}'.",
                                 typeToString(cond)));
            }
          }
          loopDepth_++;
          if (node.body) analyzeStatement(*node.body);
          loopDepth_--;
        } else if constexpr (std::is_same_v<T, zara::ast::DoWhileStmt>) {
          loopDepth_++;
          if (node.body) analyzeStatement(*node.body);
          loopDepth_--;
          if (node.condition) {
            Type cond = analyzeExpr(*node.condition);
            if (!cond.isUnknown() && cond.kind != TypeKind::Bool &&
                !cond.isNumeric()) {
              report(node.condition->line, node.condition->column,
                     std::format("Do-while condition must be boolean or numeric, got '{}'.",
                                 typeToString(cond)));
            }
          }
        } else if constexpr (std::is_same_v<T, zara::ast::ForStmt>) {
          pushScope();
          if (node.initializer) analyzeStatement(*node.initializer);
          if (node.condition) {
            Type cond = analyzeExpr(*node.condition);
            if (!cond.isUnknown() && cond.kind != TypeKind::Bool &&
                !cond.isNumeric()) {
              report(node.condition->line, node.condition->column,
                     std::format("For condition must be boolean or numeric, got '{}'.",
                                 typeToString(cond)));
            }
          }
          if (node.update) analyzeExpr(*node.update);
          loopDepth_++;
          if (node.body) analyzeStatement(*node.body);
          loopDepth_--;
          popScope();
        } else if constexpr (std::is_same_v<T, zara::ast::ReturnStmt>) {
          if (!currentReturnType_.has_value()) {
            report(stmt.line, stmt.column,
                   "Return statement used outside of a function.");
            if (node.value) analyzeExpr(*node.value);
            return;
          }
          if (!node.value) {
            if (currentReturnType_->kind != TypeKind::Void &&
                !currentReturnType_->isUnknown()) {
              report(stmt.line, stmt.column,
                     std::format("Non-void function must return a value of type '{}'.",
                                 typeToString(*currentReturnType_)));
            }
            return;
          }
          Type ret = analyzeExpr(*node.value);
          if (!isAssignable(*currentReturnType_, ret)) {
            report(node.value->line, node.value->column,
                   std::format("Return type mismatch: expected '{}', got '{}'.",
                               typeToString(*currentReturnType_), typeToString(ret)));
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
  for (const auto &s : block.statements) {
    if (s) analyzeStatement(*s);
  }
  if (createScope) popScope();
}

void SemanticAnalyzer::analyzeVarDecl(const zara::ast::VarDeclStmt &decl) {
  Type declaredType = typeFromName(decl.typeName);
  // If it's a named class, allow unknown-at-declare? Keep as class type.
  if (declaredType.kind == TypeKind::Class) {
    // It's fine even if class not seen in some cases; allow.
  }

  if (decl.initializer) {
    Type initType = analyzeExpr(*decl.initializer);
    if (!isAssignable(declaredType, initType)) {
      report(decl.line, decl.column,
             std::format("Cannot initialize '{}' of type '{}' with value of type '{}'.",
                         decl.name, typeToString(declaredType), typeToString(initType)));
    }
  }

  SymbolInfo sym;
  sym.name = decl.name;
  sym.type = declaredType;
  sym.line = decl.line;
  sym.column = decl.column;
  if (!declare(sym)) {
    report(decl.line, decl.column,
           std::format("Redeclaration of '{}' in the same scope.", decl.name));
  }
}
void SemanticAnalyzer::analyzeFunctionDecl(
    const zara::ast::FunctionDeclStmt &decl, bool isMethod) {
  Type returnType = decl.returnType ? typeFromName(*decl.returnType) : Type::Void();

  // If this is a top-level function, it was predeclared. For methods or nested
  // functions, declare now if needed.
  if (isMethod) {
    SymbolInfo sym;
    sym.name = decl.name;
    sym.type = returnType;
    sym.isFunction = true;
    sym.line = decl.line;
    sym.column = decl.column;
    for (const auto &p : decl.parameters) sym.paramTypes.push_back(typeFromName(p.typeName));
    if (!declare(sym)) {
      report(decl.line, decl.column,
             std::format("Redeclaration of method '{}' in the same scope.", decl.name));
    }
  } else {
    // ensure symbol exists in current scope (global predecl did it; but handle nested)
    SymbolInfo *existing = lookupLocal(decl.name);
    if (!existing) {
      SymbolInfo sym;
      sym.name = decl.name;
      sym.type = returnType;
      sym.isFunction = true;
      sym.line = decl.line;
      sym.column = decl.column;
      for (const auto &p : decl.parameters) sym.paramTypes.push_back(typeFromName(p.typeName));
      (void)declare(sym);
    }
  }

  pushScope();
  auto prevReturn = currentReturnType_;
  currentReturnType_ = returnType;

  for (const auto &param : decl.parameters) {
    SymbolInfo ps;
    ps.name = param.name;
    ps.type = typeFromName(param.typeName);
    ps.line = param.line;
    ps.column = param.column;
    if (!declare(ps)) {
      report(param.line, param.column,
             std::format("Duplicate parameter '{}' in function '{}'.", param.name, decl.name));
    }
  }

  // Analyze body without creating an extra scope (we already created one for params).
  analyzeBlock(decl.body, false);

  // For non-void functions, we could require a return, but AST doesn't guarantee.
  // Keep this as a soft rule only when obvious? We'll skip mandatory-return to avoid false positives.

  currentReturnType_ = prevReturn;
  popScope();
}

void SemanticAnalyzer::analyzeClassDecl(const zara::ast::ClassDeclStmt &decl) {
  // Class symbol was predeclared at global scope.
  pushScope();
  auto prevInClass = inClassMethod_;
  auto prevClassName = currentClassName_;
  inClassMethod_ = true;
  currentClassName_ = decl.name;

  // declare fields
  for (const auto &field : decl.fields) {
    analyzeVarDecl(field);
  }
  // declare/analyze methods
  for (const auto &method : decl.methods) {
    analyzeFunctionDecl(method, true);
  }

  inClassMethod_ = prevInClass;
  currentClassName_ = prevClassName;
  popScope();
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
          SymbolInfo *sym = lookup(node.name);
          if (!sym) {
            report(expr.line, expr.column,
                   std::format("Undeclared identifier '{}'.", node.name));
            return Type::Unknown();
          }
          return sym->type;
        } else if constexpr (std::is_same_v<T, zara::ast::ThisExpr>) {
          if (!inClassMethod_ || currentClassName_.empty()) {
            report(expr.line, expr.column, "'this' used outside of a class method.");
            return Type::Unknown();
          }
          return Type::Class(currentClassName_);
        } else if constexpr (std::is_same_v<T, zara::ast::UnaryExpr>) {
          Type operand = node.operand ? analyzeExpr(*node.operand) : Type::Unknown();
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
            // still produce bool for comparisons when possible
            if (node.operatorType == zara::ast::OperatorType::GREATERTHAN ||
                node.operatorType == zara::ast::OperatorType::EQUAL) {
              return Type::Bool();
            }
            return Type::Unknown();
          }
          using Op = zara::ast::OperatorType;
          if (node.operatorType == Op::ADD || node.operatorType == Op::SUBTRACT ||
              node.operatorType == Op::MULTIPLY || node.operatorType == Op::DIVIDE) {
            if (!left.isNumeric() || !right.isNumeric()) {
              report(expr.line, expr.column,
                     std::format("Operator '{}' requires numeric operands, got '{}' and '{}'.",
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
                     std::format("Operator '>' requires numeric operands, got '{}' and '{}'.",
                                 typeToString(left), typeToString(right)));
            }
            return Type::Bool();
          }
          if (node.operatorType == Op::EQUAL) {
            bool ok = (left.isNumeric() && right.isNumeric()) || sameType(left, right);
            if (!ok) {
              report(expr.line, expr.column,
                     std::format("Operator '==' cannot compare '{}' and '{}'.",
                                 typeToString(left), typeToString(right)));
            }
            return Type::Bool();
          }
          return Type::Unknown();
        } else if constexpr (std::is_same_v<T, zara::ast::AssignExpr>) {
          Type target = node.target ? analyzeExpr(*node.target) : Type::Unknown();
          Type value = node.value ? analyzeExpr(*node.value) : Type::Unknown();
          if (!node.target) return Type::Unknown();
          // ensure target is assignable lvalue shape
          const bool lvalue =
              std::holds_alternative<zara::ast::IdentifierExpr>(node.target->node) ||
              std::holds_alternative<zara::ast::MemberAccessExpr>(node.target->node) ||
              std::holds_alternative<zara::ast::IndexExpr>(node.target->node);
          if (!lvalue) {
            report(expr.line, expr.column, "Invalid assignment target.");
          }
          if (!target.isUnknown() && !value.isUnknown() && !isAssignable(target, value)) {
            report(expr.line, expr.column,
                   std::format("Cannot assign '{}' to target of type '{}'.",
                               typeToString(value), typeToString(target)));
          }
          return target;
        } else if constexpr (std::is_same_v<T, zara::ast::CallExpr>) {
          // Try resolve direct function call by identifier
          if (node.callee) {
            if (const auto *id = std::get_if<zara::ast::IdentifierExpr>(&node.callee->node)) {
              SymbolInfo *sym = lookup(id->name);
              if (!sym) {
                report(expr.line, expr.column,
                       std::format("Call to undeclared function '{}'.", id->name));
                for (const auto &arg : node.arguments) { if (arg) (void)analyzeExpr(*arg); }
                return Type::Unknown();
              }
              if (!sym->isFunction) {
                report(expr.line, expr.column,
                       std::format("'{}' is not a function.", id->name));
                for (const auto &arg : node.arguments) { if (arg) (void)analyzeExpr(*arg); }
                return Type::Unknown();
              }
              if (sym->paramTypes.size() != node.arguments.size()) {
                report(expr.line, expr.column,
                       std::format("Function '{}' expects {} argument(s), got {}.",
                                   id->name, sym->paramTypes.size(), node.arguments.size()));
              }
              size_t n = std::min(sym->paramTypes.size(), node.arguments.size());
              for (size_t i = 0; i < n; ++i) {
                if (!node.arguments[i]) continue;
                Type at = analyzeExpr(*node.arguments[i]);
                if (!isAssignable(sym->paramTypes[i], at)) {
                  report(node.arguments[i]->line, node.arguments[i]->column,
                         std::format("Argument {} of '{}' expects '{}', got '{}'.",
                                     i + 1, id->name, typeToString(sym->paramTypes[i]),
                                     typeToString(at)));
                }
              }
              for (size_t i = n; i < node.arguments.size(); ++i) {
                if (node.arguments[i]) analyzeExpr(*node.arguments[i]);
              }
              return sym->type;
            } else {
              // member/callee expression call: analyze callee and args, unknown return
              (void)analyzeExpr(*node.callee);
              for (const auto &arg : node.arguments) { if (arg) (void)analyzeExpr(*arg); }
              return Type::Unknown();
            }
          }
          return Type::Unknown();
        } else if constexpr (std::is_same_v<T, zara::ast::MemberAccessExpr>) {
          if (node.object) {
            Type objType = analyzeExpr(*node.object);
            // Without class field/method type metadata, be permissive.
            (void)objType;
          }
          return Type::Unknown();
        } else if constexpr (std::is_same_v<T, zara::ast::IndexExpr>) {
          Type arrType = node.array ? analyzeExpr(*node.array) : Type::Unknown();
          Type idxType = node.index ? analyzeExpr(*node.index) : Type::Unknown();
          if (!arrType.isUnknown() && arrType.kind != TypeKind::Array) {
            report(expr.line, expr.column,
                   std::format("Indexing requires an array, got '{}'.", typeToString(arrType)));
          }
          if (!idxType.isUnknown() && idxType.kind != TypeKind::Int) {
            report(node.index ? node.index->line : expr.line,
                   node.index ? node.index->column : expr.column,
                   std::format("Array index must be 'int', got '{}'.", typeToString(idxType)));
          }
          // element type unknown in current AST
          return Type::Unknown();
        } else if constexpr (std::is_same_v<T, zara::ast::NewExpr>) {
          for (const auto &arg : node.arguments) {
            if (arg) (void)analyzeExpr(*arg);
          }
          if (node.arraySize) {
            Type sz = analyzeExpr(*node.arraySize);
            if (!sz.isUnknown() && sz.kind != TypeKind::Int) {
              report(node.arraySize->line, node.arraySize->column,
                     std::format("Array size must be 'int', got '{}'.", typeToString(sz)));
            }
            return Type::Array();
          }
          // constructor call: typeName may be builtin or class
          return typeFromName(node.typeName);
        } else if constexpr (std::is_same_v<T, zara::ast::InitializerListExpr>) {
          // ensure elements are analyzed
          Type first = Type::Unknown();
          for (size_t i = 0; i < node.elements.size(); ++i) {
            if (!node.elements[i]) continue;
            Type t = analyzeExpr(*node.elements[i]);
            if (i == 0) first = t;
            else if (!first.isUnknown() && !t.isUnknown() && !isAssignable(first, t) && !isAssignable(t, first)) {
              // mixed types; keep permissive but note? avoid noisy errors.
            }
          }
          // initializer list used for arrays/stacks; return Array as generic
          return Type::Array();
        }
        return Type::Unknown();
      },
      expr.node);
}

} // namespace zara::semantic
