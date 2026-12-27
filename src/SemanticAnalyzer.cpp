#include "SemanticAnalyzer.hpp"

#include <exception>
#include <format>
#include <unordered_set>
#include <variant>

#include "Analyzer/DeclarationCollector.hpp"
#include "Analyzer/ExpressionAnalyzer.hpp"
#include "Analyzer/StatementAnalyzer.hpp"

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
    return type.elementTypeName.empty() ? "array"
                                        : type.elementTypeName + "[]";
  case TypeKind::Stack:
    return type.elementTypeName.empty() ? "stack"
                                        : "stack<" + type.elementTypeName + ">";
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
  if (name == "int")
    return Type::Int();
  if (name == "float")
    return Type::Float();
  if (name == "string")
    return Type::String();
  if (name == "array")
    return Type::Array();
  if (name == "stack")
    return Type::Stack();
  if (name == "void")
    return Type::Void();
  if (name == "bool")
    return Type::Bool();
  if (name.ends_with("[]")) {
    const std::string base(name.substr(0, name.size() - 2));
    if (base == "array" || base == "stack") {
      return Type::Array();
    }
    return Type::Array(base);
  }
  return Type::Class(std::string(name));
}

namespace {

void validateTypeName(SemanticContext &context, const std::string &typeName,
                      size_t line, size_t column, std::string_view where,
                      bool allowVoid = false) {
  if (!context.isValidTypeName(typeName, allowVoid)) {
    context.report(line, column,
                   std::format("Unknown type '{}' {}", typeName, where));
  }
}

[[nodiscard]] std::optional<long long>
intConstantValue(const zara::ast::Expr &expr) {
  if (const auto *lit = std::get_if<zara::ast::LiteralExpr>(&expr.node)) {
    if (lit->kind == zara::ast::LiteralKind::INT) {
      try {
        return std::stoll(lit->value);
      } catch (const std::exception &) {
        return std::nullopt;
      }
    }
  }
  if (const auto *unary = std::get_if<zara::ast::UnaryExpr>(&expr.node);
      unary && unary->operatorType == zara::ast::OperatorType::SUBTRACT &&
      unary->operand) {
    if (const auto value = intConstantValue(*unary->operand)) {
      return -*value;
    }
  }
  return std::nullopt;
}

} // namespace

void SemanticAnalyzer::analyze(const zara::ast::Program &program) {
  context_.reset();
  context_.pushScope(); // global scope

  DeclarationCollector collector(context_);
  collector.collect(program);

  for (const auto &stmtPtr : program.statements) {
    if (stmtPtr)
      StatementAnalyzer::analyzeStatement(context_, *stmtPtr);
  }

  context_.popScope();
}

void DeclarationCollector::collect(const zara::ast::Program &program) {
  // Keep free functions and class shells first so forward references work.
  std::vector<std::pair<const zara::ast::ClassDeclStmt *,
                        std::pair<size_t, size_t>>>
      classDecls;
  for (const auto &stmtPtr : program.statements) {
    if (!stmtPtr)
      continue;
    if (const auto *fn =
            std::get_if<zara::ast::FunctionDeclStmt>(&stmtPtr->node)) {
      if (fn->returnType) {
        validateTypeName(context_, *fn->returnType, fn->line, fn->column,
                         std::format("for return type of function '{}'.",
                                     fn->name),
                         true);
      }
      for (const auto &p : fn->parameters) {
        validateTypeName(context_, p.typeName, p.line, p.column,
                         std::format("for parameter '{}' of function '{}'.",
                                     p.name, fn->name));
      }
      SymbolInfo sym;
      sym.name = fn->name;
      sym.type = fn->returnType ? typeFromName(*fn->returnType) : Type::Void();
      sym.isFunction = true;
      sym.line = fn->line;
      sym.column = fn->column;
      for (const auto &p : fn->parameters) {
        sym.paramTypes.push_back(typeFromName(p.typeName));
      }
      if (!context_.declare(sym)) {
        context_.report(
            fn->line, fn->column,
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
      if (!context_.declare(sym)) {
        context_.report(
            stmtPtr->line, stmtPtr->column,
            std::format("Redeclaration of class '{}' in the same scope.",
                        cls->name));
        continue;
      }
      ClassInfo info;
      info.name = cls->name;
      info.baseClass = cls->baseClass;
      context_.registerClass(std::move(info));
      classDecls.emplace_back(cls, std::make_pair(stmtPtr->line, stmtPtr->column));
    }
  }

  // Validate inheritance and record each class's fields and methods.
  for (const auto &[cls, location] : classDecls) {
    const auto [line, column] = location;
    if (cls->baseClass) {
      const std::string &base = *cls->baseClass;
      if (typeFromName(base).kind != TypeKind::Class) {
        context_.report(line, column,
                        std::format("Cannot inherit from built-in type '{}'.",
                                    base));
      } else if (!context_.findClass(base)) {
        context_.report(line, column,
                        std::format("Unknown parent class '{}'.", base));
      } else {
        std::string current = base;
        bool circular = false;
        for (std::size_t steps = 0; steps <= program.statements.size();
             ++steps) {
          if (current == cls->name) {
            circular = true;
            break;
          }
          const ClassInfo *parent = context_.findClass(current);
          if (!parent || !parent->baseClass)
            break;
          current = *parent->baseClass;
        }
        if (circular) {
          context_.report(line, column,
                          std::format("Circular inheritance involving class '{}'.",
                                      cls->name));
        }
      }
    }

    ClassInfo info;
    info.name = cls->name;
    info.baseClass = cls->baseClass;
    // A parent class may not be extended through a circular chain.
    std::unordered_set<std::string> visited{cls->name};
    std::string ancestor = cls->baseClass.value_or("");
    for (std::size_t steps = 0; !ancestor.empty() &&
                                steps <= context_.classHierarchy().size();
         ++steps) {
      if (!visited.insert(ancestor).second) {
        break;
      }
      const ClassInfo *parentInfo = context_.findClass(ancestor);
      if (!parentInfo)
        break;
      for (const auto &field : cls->fields) {
        if (parentInfo->members.contains(field.name)) {
          context_.report(
              field.line, field.column,
              std::format("The variable name '{}' is being used in the parent "
                          "class '{}'",
                          field.name, ancestor));
        }
      }
      ancestor = parentInfo->baseClass.value_or("");
    }
    for (const auto &field : cls->fields) {
      validateTypeName(context_, field.typeName, field.line, field.column,
                       std::format("for field '{}' in class '{}'.", field.name,
                                   cls->name));
      SymbolInfo sym;
      sym.name = field.name;
      sym.type = typeFromName(field.typeName);
      sym.line = field.line;
      sym.column = field.column;
      if (!info.members.emplace(field.name, sym).second) {
        context_.report(field.line, field.column,
                        std::format("Redeclaration of field '{}' in class '{}'.",
                                    field.name, cls->name));
      }
    }
    for (const auto &method : cls->methods) {
      if (method.returnType) {
        validateTypeName(context_, *method.returnType, method.line,
                         method.column,
                         std::format("for return type of method '{}' in class "
                                     "'{}'.",
                                     method.name, cls->name),
                         true);
      }
      for (const auto &p : method.parameters) {
        validateTypeName(context_, p.typeName, p.line, p.column,
                         std::format("for parameter '{}' of method '{}'.",
                                     p.name, method.name));
      }
      SymbolInfo sym;
      sym.name = method.name;
      sym.type =
          method.returnType ? typeFromName(*method.returnType) : Type::Void();
      sym.isFunction = true;
      sym.line = method.line;
      sym.column = method.column;
      for (const auto &p : method.parameters)
        sym.paramTypes.push_back(typeFromName(p.typeName));
      if (!info.members.emplace(method.name, sym).second) {
        context_.report(method.line, method.column,
                        std::format("Redeclaration of method '{}' in class '{}'.",
                                    method.name, cls->name));
      }
    }
    context_.registerClass(std::move(info));
  }
}

void StatementAnalyzer::analyzeStatement(SemanticContext &context,
                                         const zara::ast::Stmt &stmt) {
  std::visit(StatementAnalyzer{context, stmt}, stmt.node);
}

void StatementAnalyzer::analyzeBlock(SemanticContext &context,
                                     const zara::ast::BlockStmt &block,
                                     bool createScope) {
  if (createScope)
    context.pushScope();
  for (const auto &s : block.statements) {
    if (s)
      analyzeStatement(context, *s);
  }
  if (createScope)
    context.popScope();
}

void StatementAnalyzer::analyzeVarDecl(SemanticContext &context,
                                       const zara::ast::VarDeclStmt &decl) {
  validateTypeName(context, decl.typeName, decl.line, decl.column,
                   std::format("in declaration of '{}'.", decl.name));
  Type declaredType = typeFromName(decl.typeName);
  if (decl.initializer) {
    Type initType = ExpressionAnalyzer::analyzeExpr(context, *decl.initializer);
    if (!context.isAssignable(declaredType, initType)) {
      context.report(
          decl.line, decl.column,
          std::format(
              "Cannot initialize '{}' of type '{}' with value of type '{}'.",
              decl.name, typeToString(declaredType), typeToString(initType)));
    }
    if (const auto *list = std::get_if<zara::ast::InitializerListExpr>(
            &decl.initializer->node)) {
      context.recordArraySize(decl.name, list->elements.size());
    } else if (const auto *nw =
                   std::get_if<zara::ast::NewExpr>(&decl.initializer->node);
               nw && nw->isArrayAllocation && nw->arraySize) {
      if (const auto sz = intConstantValue(*nw->arraySize)) {
        if (*sz >= 0) {
          context.recordArraySize(decl.name, static_cast<size_t>(*sz));
        }
      }
    }
  }

  SymbolInfo sym;
  sym.name = decl.name;
  sym.type = declaredType;
  sym.line = decl.line;
  sym.column = decl.column;
  if (!context.declare(sym)) {
    context.report(
        decl.line, decl.column,
        std::format("Redeclaration of '{}' in the same scope.", decl.name));
  }
}

void StatementAnalyzer::analyzeFunctionDecl(
    SemanticContext &context, const zara::ast::FunctionDeclStmt &decl,
    bool isMethod) {
  Type returnType =
      decl.returnType ? typeFromName(*decl.returnType) : Type::Void();

  if (isMethod) {
    SymbolInfo sym;
    sym.name = decl.name;
    sym.type = returnType;
    sym.isFunction = true;
    sym.line = decl.line;
    sym.column = decl.column;
    for (const auto &p : decl.parameters)
      sym.paramTypes.push_back(typeFromName(p.typeName));
    if (!context.declare(sym)) {
      context.report(
          decl.line, decl.column,
          std::format("Redeclaration of method '{}' in the same scope.",
                      decl.name));
    }
  } else {
    SymbolInfo *existing = context.lookupLocal(decl.name);
    if (!existing) {
      SymbolInfo sym;
      sym.name = decl.name;
      sym.type = returnType;
      sym.isFunction = true;
      sym.line = decl.line;
      sym.column = decl.column;
      for (const auto &p : decl.parameters)
        sym.paramTypes.push_back(typeFromName(p.typeName));
      (void)context.declare(sym);
    }
  }

  context.pushScope();
  auto prevReturn = context.currentReturnType();
  context.setCurrentReturnType(returnType);

  for (const auto &param : decl.parameters) {
    SymbolInfo ps;
    ps.name = param.name;
    ps.type = typeFromName(param.typeName);
    ps.line = param.line;
    ps.column = param.column;
    if (!context.declare(ps)) {
      context.report(param.line, param.column,
                     std::format("Duplicate parameter '{}' in function '{}'.",
                                 param.name, decl.name));
    }
  }

  analyzeBlock(context, decl.body, false);

  context.setCurrentReturnType(prevReturn);
  context.popScope();
}

void StatementAnalyzer::analyzeClassDecl(SemanticContext &context,
                                         const zara::ast::ClassDeclStmt &decl) {
  context.pushScope();
  auto prevInClass = context.inClassMethod();
  auto prevClassName = context.currentClassName();
  context.setInClassMethod(true);
  context.setCurrentClassName(decl.name);

  // Make inherited fields available unqualified inside derived methods;
  // methods themselves are resolved through the class hierarchy so that
  // overriding does not trigger a duplicate-declaration error.
  const ClassInfo *info = context.findClass(decl.name);
  std::string parent = info && info->baseClass ? *info->baseClass : "";
  std::unordered_set<std::string> visited{decl.name};
  for (std::size_t steps = 0; !parent.empty() &&
                               steps <= context.classHierarchy().size();
       ++steps) {
    if (!visited.insert(parent).second)
      break;
    const ClassInfo *parentInfo = context.findClass(parent);
    if (!parentInfo)
      break;
    for (const auto &[fieldName, fieldSym] : parentInfo->members) {
      if (!fieldSym.isFunction && !context.lookupLocal(fieldName)) {
        (void)context.declare(fieldSym);
      }
    }
    parent = parentInfo->baseClass.value_or("");
  }

  for (const auto &field : decl.fields) {
    analyzeVarDecl(context, field);
  }
  for (const auto &method : decl.methods) {
    analyzeFunctionDecl(context, method, true);
  }

  context.setInClassMethod(prevInClass);
  context.setCurrentClassName(prevClassName);
  context.popScope();
}

void StatementAnalyzer::operator()(const zara::ast::ExprStmt &node) const {
  if (node.expression)
    (void)ExpressionAnalyzer::analyzeExpr(context_, *node.expression);
}
void StatementAnalyzer::operator()(const zara::ast::VarDeclStmt &node) const {
  analyzeVarDecl(context_, node);
}
void StatementAnalyzer::operator()(const zara::ast::BlockStmt &node) const {
  analyzeBlock(context_, node, true);
}
void StatementAnalyzer::operator()(const zara::ast::IfStmt &node) const {
  if (node.condition) {
    Type cond = ExpressionAnalyzer::analyzeExpr(context_, *node.condition);
    if (!cond.isUnknown() && cond.kind != TypeKind::Bool && !cond.isNumeric()) {
      context_.report(
          node.condition->line, node.condition->column,
          std::format("If condition must be boolean or numeric, got '{}'.",
                      typeToString(cond)));
    }
  }
  if (node.thenBranch)
    analyzeStatement(context_, *node.thenBranch);
  if (node.elseBranch)
    analyzeStatement(context_, *node.elseBranch);
}
void StatementAnalyzer::operator()(const zara::ast::WhileStmt &node) const {
  if (node.condition) {
    Type cond = ExpressionAnalyzer::analyzeExpr(context_, *node.condition);
    if (!cond.isUnknown() && cond.kind != TypeKind::Bool && !cond.isNumeric()) {
      context_.report(
          node.condition->line, node.condition->column,
          std::format("While condition must be boolean or numeric, got '{}'.",
                      typeToString(cond)));
    }
  }
  context_.enterLoop();
  if (node.body)
    analyzeStatement(context_, *node.body);
  context_.leaveLoop();
}
void StatementAnalyzer::operator()(const zara::ast::DoWhileStmt &node) const {
  context_.enterLoop();
  if (node.body)
    analyzeStatement(context_, *node.body);
  context_.leaveLoop();
  if (node.condition) {
    Type cond = ExpressionAnalyzer::analyzeExpr(context_, *node.condition);
    if (!cond.isUnknown() && cond.kind != TypeKind::Bool && !cond.isNumeric()) {
      context_.report(
          node.condition->line, node.condition->column,
          std::format(
              "Do-while condition must be boolean or numeric, got '{}'.",
              typeToString(cond)));
    }
  }
}
void StatementAnalyzer::operator()(const zara::ast::ForStmt &node) const {
  context_.pushScope();
  if (node.initializer)
    analyzeStatement(context_, *node.initializer);
  if (node.condition) {
    Type cond = ExpressionAnalyzer::analyzeExpr(context_, *node.condition);
    if (!cond.isUnknown() && cond.kind != TypeKind::Bool && !cond.isNumeric()) {
      context_.report(
          node.condition->line, node.condition->column,
          std::format("For condition must be boolean or numeric, got '{}'.",
                      typeToString(cond)));
    }
  }
  if (node.update)
    (void)ExpressionAnalyzer::analyzeExpr(context_, *node.update);
  context_.enterLoop();
  if (node.body)
    analyzeStatement(context_, *node.body);
  context_.leaveLoop();
  context_.popScope();
}
void StatementAnalyzer::operator()(const zara::ast::ReturnStmt &node) const {
  auto currentReturnType = context_.currentReturnType();
  if (!currentReturnType.has_value()) {
    context_.report(stmt_.line, stmt_.column,
                    "Return statement used outside of a function.");
    if (node.value)
      (void)ExpressionAnalyzer::analyzeExpr(context_, *node.value);
    return;
  }
  if (!node.value) {
    if (currentReturnType->kind != TypeKind::Void &&
        !currentReturnType->isUnknown()) {
      context_.report(
          stmt_.line, stmt_.column,
          std::format("Non-void function must return a value of type '{}'.",
                      typeToString(*currentReturnType)));
    }
    return;
  }
  Type ret = ExpressionAnalyzer::analyzeExpr(context_, *node.value);
  if (!context_.isAssignable(*currentReturnType, ret)) {
    context_.report(
        node.value->line, node.value->column,
        std::format("Return type mismatch: expected '{}', got '{}'.",
                    typeToString(*currentReturnType), typeToString(ret)));
  }
}
void StatementAnalyzer::operator()(
    const zara::ast::FunctionDeclStmt &node) const {
  analyzeFunctionDecl(context_, node, false);
}
void StatementAnalyzer::operator()(const zara::ast::ClassDeclStmt &node) const {
  analyzeClassDecl(context_, node);
}

Type ExpressionAnalyzer::analyzeExpr(SemanticContext &context,
                                     const zara::ast::Expr &expr) {
  return std::visit(ExpressionAnalyzer{context, expr}, expr.node);
}

Type ExpressionAnalyzer::operator()(const zara::ast::LiteralExpr &node) const {
  switch (node.kind) {
  case zara::ast::LiteralKind::INT:
    return Type::Int();
  case zara::ast::LiteralKind::FLOAT:
    return Type::Float();
  case zara::ast::LiteralKind::STRING:
    return Type::String();
  case zara::ast::LiteralKind::BOOL:
    return Type::Bool();
  }
  return Type::Unknown();
}

Type ExpressionAnalyzer::operator()(
    const zara::ast::IdentifierExpr &node) const {
  SymbolInfo *sym = context_.lookup(node.name);
  if (!sym) {
    context_.report(expr_.line, expr_.column,
                    std::format("Undeclared identifier '{}'.", node.name));
    return Type::Unknown();
  }
  return sym->type;
}

Type ExpressionAnalyzer::operator()(const zara::ast::ThisExpr &) const {
  if (!context_.inClassMethod() || context_.currentClassName().empty()) {
    context_.report(expr_.line, expr_.column,
                    "'this' used outside of a class method.");
    return Type::Unknown();
  }
  return Type::Class(context_.currentClassName());
}

Type ExpressionAnalyzer::operator()(const zara::ast::UnaryExpr &node) const {
  Type operand =
      node.operand ? analyzeExpr(context_, *node.operand) : Type::Unknown();
  if (operand.isUnknown())
    return node.operatorType == zara::ast::OperatorType::NOT ? Type::Bool()
                                                             : Type::Unknown();
  if (node.operatorType == zara::ast::OperatorType::NOT) {
    if (operand.kind != TypeKind::Bool && !operand.isNumeric()) {
      context_.report(
          expr_.line, expr_.column,
          std::format("Unary '!' requires boolean or numeric operand, got '{}'.",
                      typeToString(operand)));
    }
    return Type::Bool();
  }
  if (!operand.isNumeric()) {
    context_.report(
        expr_.line, expr_.column,
        std::format("Unary '{}' requires numeric operand, got '{}'.",
                    zara::ast::operatorToString(node.operatorType),
                    typeToString(operand)));
    return Type::Unknown();
  }
  return operand;
}

Type ExpressionAnalyzer::operator()(const zara::ast::BinaryExpr &node) const {
  Type left = node.left ? analyzeExpr(context_, *node.left) : Type::Unknown();
  Type right =
      node.right ? analyzeExpr(context_, *node.right) : Type::Unknown();
  using Op = zara::ast::OperatorType;
  const bool isBoolResult =
      node.operatorType == Op::GREATERTHAN ||
      node.operatorType == Op::GREATEREQUAL ||
      node.operatorType == Op::LESSTHAN ||
      node.operatorType == Op::LESSEQUAL ||
      node.operatorType == Op::EQUAL ||
      node.operatorType == Op::NOTEQUAL ||
      node.operatorType == Op::AND ||
      node.operatorType == Op::OR;

  if (left.isUnknown() || right.isUnknown()) {
    return isBoolResult ? Type::Bool() : Type::Unknown();
  }

  if (node.operatorType == Op::ADD || node.operatorType == Op::SUBTRACT ||
      node.operatorType == Op::MULTIPLY || node.operatorType == Op::DIVIDE) {
    if (!left.isNumeric() || !right.isNumeric()) {
      context_.report(
          expr_.line, expr_.column,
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
  if (node.operatorType == Op::GREATERTHAN ||
      node.operatorType == Op::GREATEREQUAL ||
      node.operatorType == Op::LESSTHAN ||
      node.operatorType == Op::LESSEQUAL) {
    if (!left.isNumeric() || !right.isNumeric()) {
      context_.report(
          expr_.line, expr_.column,
          std::format(
              "Operator '{}' requires numeric operands, got '{}' and '{}'.",
              zara::ast::operatorToString(node.operatorType),
              typeToString(left), typeToString(right)));
    }
    return Type::Bool();
  }
  if (node.operatorType == Op::EQUAL || node.operatorType == Op::NOTEQUAL) {
    bool ok = (left.isNumeric() && right.isNumeric()) ||
              context_.sameType(left, right);
    if (!ok) {
      context_.report(
          expr_.line, expr_.column,
          std::format("Operator '{}' cannot compare '{}' and '{}'.",
                      zara::ast::operatorToString(node.operatorType),
                      typeToString(left), typeToString(right)));
    }
    return Type::Bool();
  }
  if (node.operatorType == Op::AND || node.operatorType == Op::OR) {
    const bool leftOk = left.kind == TypeKind::Bool || left.isNumeric();
    const bool rightOk = right.kind == TypeKind::Bool || right.isNumeric();
    if (!leftOk || !rightOk) {
      context_.report(
          expr_.line, expr_.column,
          std::format(
              "Operator '{}' requires boolean or numeric operands, got '{}' and '{}'.",
              zara::ast::operatorToString(node.operatorType),
              typeToString(left), typeToString(right)));
    }
    return Type::Bool();
  }
  return Type::Unknown();
}

Type ExpressionAnalyzer::operator()(const zara::ast::AssignExpr &node) const {
  Type target =
      node.target ? analyzeExpr(context_, *node.target) : Type::Unknown();
  Type value =
      node.value ? analyzeExpr(context_, *node.value) : Type::Unknown();
  if (!node.target)
    return Type::Unknown();
  const bool lvalue =
      std::holds_alternative<zara::ast::IdentifierExpr>(node.target->node) ||
      std::holds_alternative<zara::ast::MemberAccessExpr>(node.target->node) ||
      std::holds_alternative<zara::ast::IndexExpr>(node.target->node);
  if (!lvalue) {
    context_.report(expr_.line, expr_.column, "Invalid assignment target.");
  }
  if (!target.isUnknown() && !value.isUnknown() &&
      !context_.isAssignable(target, value)) {
    if (node.target &&
        std::holds_alternative<zara::ast::IndexExpr>(node.target->node)) {
      context_.report(expr_.line, expr_.column,
                      std::format("Cannot assign '{}' to element of '{}' array.",
                                  typeToString(value), typeToString(target)));
    } else {
      context_.report(expr_.line, expr_.column,
                      std::format("Cannot assign '{}' to target of type '{}'.",
                                  typeToString(value), typeToString(target)));
    }
  }
  return target;
}

Type ExpressionAnalyzer::operator()(const zara::ast::CallExpr &node) const {
  if (node.callee) {
    if (const auto *id =
            std::get_if<zara::ast::IdentifierExpr>(&node.callee->node)) {
      SymbolInfo *sym = context_.lookup(id->name);
      if (!sym) {
        context_.report(
            expr_.line, expr_.column,
            std::format("Call to undeclared function '{}'.", id->name));
        for (const auto &arg : node.arguments) {
          if (arg)
            (void)analyzeExpr(context_, *arg);
        }
        return Type::Unknown();
      }
      if (!sym->isFunction) {
        context_.report(expr_.line, expr_.column,
                        std::format("'{}' is not a function.", id->name));
        for (const auto &arg : node.arguments) {
          if (arg)
            (void)analyzeExpr(context_, *arg);
        }
        return Type::Unknown();
      }
      if (sym->paramTypes.size() != node.arguments.size()) {
        context_.report(
            expr_.line, expr_.column,
            std::format("Function '{}' expects {} argument(s), got {}.",
                        id->name, sym->paramTypes.size(),
                        node.arguments.size()));
      }
      size_t n = std::min(sym->paramTypes.size(), node.arguments.size());
      for (size_t i = 0; i < n; ++i) {
        if (!node.arguments[i])
          continue;
        Type at = analyzeExpr(context_, *node.arguments[i]);
        if (!context_.isAssignable(sym->paramTypes[i], at)) {
          context_.report(
              node.arguments[i]->line, node.arguments[i]->column,
              std::format("Argument {} of '{}' expects '{}', got '{}'.", i + 1,
                          id->name, typeToString(sym->paramTypes[i]),
                          typeToString(at)));
        }
      }
      for (size_t i = n; i < node.arguments.size(); ++i) {
        if (node.arguments[i])
          (void)analyzeExpr(context_, *node.arguments[i]);
      }
      return sym->type;
    }
    if (const auto *mem =
            std::get_if<zara::ast::MemberAccessExpr>(&node.callee->node)) {
      Type objType =
          mem->object ? analyzeExpr(context_, *mem->object) : Type::Unknown();
      const SymbolInfo *method = nullptr;
      if (objType.kind == TypeKind::Class) {
        method = context_.resolveMethod(objType.className, mem->member);
        if (!method) {
          context_.report(expr_.line, expr_.column,
                          std::format("Class '{}' has no method '{}'.",
                                      objType.className, mem->member));
        }
      }
      if (method && method->paramTypes.size() != node.arguments.size()) {
        context_.report(expr_.line, expr_.column,
                        std::format("Method '{}' expects {} argument(s), got {}.",
                                    mem->member, method->paramTypes.size(),
                                    node.arguments.size()));
      }
      const std::size_t count =
          method ? std::min(method->paramTypes.size(), node.arguments.size())
                 : node.arguments.size();
      for (std::size_t i = 0; i < count; ++i) {
        if (!node.arguments[i])
          continue;
        Type at = analyzeExpr(context_, *node.arguments[i]);
        if (method && !context_.isAssignable(method->paramTypes[i], at)) {
          context_.report(node.arguments[i]->line, node.arguments[i]->column,
                          std::format("Argument {} of '{}' expects '{}', got '{}'.",
                                      i + 1, mem->member,
                                      typeToString(method->paramTypes[i]),
                                      typeToString(at)));
        }
      }
      return method ? method->type : Type::Unknown();
    }
    (void)analyzeExpr(context_, *node.callee);
    for (const auto &arg : node.arguments) {
      if (arg)
        (void)analyzeExpr(context_, *arg);
    }
    return Type::Unknown();
  }
  return Type::Unknown();
}

Type ExpressionAnalyzer::operator()(
    const zara::ast::MemberAccessExpr &node) const {
  Type objType =
      node.object ? analyzeExpr(context_, *node.object) : Type::Unknown();
  if (objType.kind == TypeKind::Class) {
    if (const SymbolInfo *field =
            context_.resolveField(objType.className, node.member)) {
      return field->type;
    }
    if (!context_.resolveMethod(objType.className, node.member)) {
      context_.report(expr_.line, expr_.column,
                      std::format("Class '{}' has no member '{}'.",
                                  objType.className, node.member));
    }
  }
  return Type::Unknown();
}

Type ExpressionAnalyzer::operator()(const zara::ast::IndexExpr &node) const {
  Type arrType =
      node.array ? analyzeExpr(context_, *node.array) : Type::Unknown();
  Type idxType =
      node.index ? analyzeExpr(context_, *node.index) : Type::Unknown();
  if (!arrType.isUnknown() && arrType.kind != TypeKind::Array) {
    context_.report(expr_.line, expr_.column,
                    std::format("Indexing requires an array, got '{}'.",
                                typeToString(arrType)));
  }
  if (!idxType.isUnknown() && idxType.kind != TypeKind::Int) {
    context_.report(node.index ? node.index->line : expr_.line,
                    node.index ? node.index->column : expr_.column,
                    std::format("Array index must be 'int', got '{}'.",
                                typeToString(idxType)));
  }
  // Bounds checks are performed only against sizes known from initialization.
  if (node.array && node.index &&
      std::holds_alternative<zara::ast::IdentifierExpr>(node.array->node) &&
      idxType.kind == TypeKind::Int) {
    const auto &id = std::get<zara::ast::IdentifierExpr>(node.array->node);
    if (const auto size = context_.arraySize(id.name)) {
      if (const auto idx = intConstantValue(*node.index)) {
        if (*idx < 0 || static_cast<size_t>(*idx) >= *size) {
          context_.report(node.index->line, node.index->column,
                          std::format("Array index {} is out of bounds for "
                                      "size {}.",
                                      *idx, *size));
        }
      }
    }
  }
  return arrType.kind == TypeKind::Array && !arrType.elementTypeName.empty()
             ? typeFromName(arrType.elementTypeName)
             : Type::Unknown();
}

Type ExpressionAnalyzer::operator()(const zara::ast::NewExpr &node) const {
  for (const auto &arg : node.arguments) {
    if (arg)
      (void)analyzeExpr(context_, *arg);
  }
  if (node.arraySize) {
    const std::string elem = SemanticContext::stripArraySuffix(node.typeName);
    if (!context_.isValidTypeName(elem)) {
      context_.report(expr_.line, expr_.column,
                      std::format("Unknown class '{}' in array allocation.",
                                  elem));
    }
    Type sz = analyzeExpr(context_, *node.arraySize);
    if (!sz.isUnknown() && sz.kind != TypeKind::Int) {
      context_.report(
          node.arraySize->line, node.arraySize->column,
          std::format("Array size must be 'int', got '{}'.", typeToString(sz)));
    } else if (const auto sz = intConstantValue(*node.arraySize)) {
      if (*sz < 0) {
        context_.report(node.arraySize->line, node.arraySize->column,
                        "Array size must be non-negative.");
      }
    }
    return Type::Array(node.typeName);
  }
  const Type result = typeFromName(node.typeName);
  if (result.kind == TypeKind::Class) {
    if (!context_.isValidTypeName(node.typeName)) {
      context_.report(expr_.line, expr_.column,
                      std::format("Unknown class '{}' in object creation.",
                                  node.typeName));
    }
  } else if (!context_.isValidTypeName(node.typeName)) {
    context_.report(expr_.line, expr_.column,
                    std::format("Cannot instantiate built-in type '{}'.",
                                node.typeName));
  }
  return result;
}

Type ExpressionAnalyzer::operator()(
    const zara::ast::InitializerListExpr &node) const {
  std::string commonElementType;
  bool mixed = false;
  for (const auto &el : node.elements) {
    if (!el)
      continue;
    Type t = analyzeExpr(context_, *el);
    if (t.isUnknown())
      continue;
    const std::string name = typeToString(t);
    if (commonElementType.empty()) {
      commonElementType = name;
    } else if (commonElementType != name) {
      // Accept numeric widening (int -> float) inside initializer lists.
      if (!((commonElementType == "int" && name == "float") ||
            (commonElementType == "float" && name == "int"))) {
        mixed = true;
      } else if (name == "float") {
        commonElementType = "float";
      }
    }
  }
  if (mixed) {
    context_.report(expr_.line, expr_.column,
                    "Initializer list elements must all have the same type.");
  }
  return Type::Array(commonElementType, true);
}

} // namespace zara::semantic