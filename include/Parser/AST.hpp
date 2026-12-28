
#ifndef PARSER_AST_HPP
#define PARSER_AST_HPP

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace zara::ast {

enum class OperatorType {
  ADD,
  SUBTRACT,
  MULTIPLY,
  DIVIDE,
  GREATERTHAN,
  EQUAL,

  // New comparison operators
  NOTEQUAL,
  LESSTHAN,
  LESSEQUAL,
  GREATEREQUAL,

  // New logical operators
  AND,
  OR,
  NOT,
};

enum class LiteralKind {
  INT,
  FLOAT,
  STRING,
  BOOL,
};

[[nodiscard]] constexpr std::string_view
operatorToString(OperatorType operatorType) noexcept {
  switch (operatorType) {
  case OperatorType::ADD:
    return "+";
  case OperatorType::SUBTRACT:
    return "-";
  case OperatorType::MULTIPLY:
    return "*";
  case OperatorType::DIVIDE:
    return "/";
  case OperatorType::GREATERTHAN:
    return ">";
  case OperatorType::EQUAL:
    return "==";
  case OperatorType::NOTEQUAL:
    return "!=";
  case OperatorType::LESSTHAN:
    return "<";
  case OperatorType::LESSEQUAL:
    return "<=";
  case OperatorType::GREATEREQUAL:
    return ">=";
  case OperatorType::AND:
    return "&&";
  case OperatorType::OR:
    return "||";
  case OperatorType::NOT:
    return "!";
  }
  return "?";
}

[[nodiscard]] constexpr std::string_view
literalKindToString(LiteralKind literalKind) noexcept {
  switch (literalKind) {
  case LiteralKind::INT:
    return "int";
  case LiteralKind::FLOAT:
    return "float";
  case LiteralKind::STRING:
    return "string";
  case LiteralKind::BOOL:
    return "bool";
  }
  return "literal";
}

struct Expr;
struct Stmt;

using ExprPtr = std::unique_ptr<Expr>;
using StmtPtr = std::unique_ptr<Stmt>;

struct LiteralExpr {
  LiteralKind kind;
  std::string value;
};

struct IdentifierExpr {
  std::string name;
};

struct ThisExpr {};

struct SuperExpr {};

struct UnaryExpr {
  OperatorType operatorType;
  ExprPtr operand;
};

struct BinaryExpr {
  OperatorType operatorType;
  ExprPtr left;
  ExprPtr right;
};

struct AssignExpr {
  ExprPtr target;
  ExprPtr value;
};

struct CallExpr {
  ExprPtr callee;
  std::vector<ExprPtr> arguments;
};

struct MemberAccessExpr {
  ExprPtr object;
  std::string member;
};

struct IndexExpr {
  ExprPtr array;
  ExprPtr index;
};

struct NewExpr {
  std::string typeName;
  std::vector<ExprPtr> arguments;
  ExprPtr arraySize;
  bool isArrayAllocation{false};
};

struct InitializerListExpr {
  std::vector<ExprPtr> elements;
};

using ExprVariant =
    std::variant<LiteralExpr, IdentifierExpr, ThisExpr, SuperExpr, UnaryExpr,
                 BinaryExpr, AssignExpr, CallExpr, MemberAccessExpr, IndexExpr,
                 NewExpr, InitializerListExpr>;

struct Expr {
  size_t line{1};
  size_t column{1};
  ExprVariant node;
};

// ============================================================================
// Statements & Declarations
// ============================================================================

struct ExprStmt {
  ExprPtr expression;
};

struct VarDeclStmt {
  size_t line{1};
  size_t column{1};
  std::string typeName;
  std::string name;
  ExprPtr initializer;
};

struct BlockStmt {
  size_t line{1};
  size_t column{1};
  std::vector<StmtPtr> statements;
};

struct IfStmt {
  ExprPtr condition;
  StmtPtr thenBranch;
  StmtPtr elseBranch;
};

struct WhileStmt {
  ExprPtr condition;
  StmtPtr body;
};

struct DoWhileStmt {
  StmtPtr body;
  ExprPtr condition;
};

struct ForStmt {
  StmtPtr initializer;
  ExprPtr condition;
  ExprPtr update;
  StmtPtr body;
};

struct ReturnStmt {
  ExprPtr value;
};

struct Parameter {
  std::string typeName;
  std::string name;
  size_t line{1};
  size_t column{1};
};

struct FunctionDeclStmt {
  size_t line{1};
  size_t column{1};
  std::string name;
  std::optional<std::string> returnType;
  std::vector<Parameter> parameters;
  BlockStmt body;
};

struct ClassDeclStmt {
  std::string name;
  std::optional<std::string> baseClass;
  std::vector<VarDeclStmt> fields;
  std::vector<FunctionDeclStmt> methods;
};

using StmtVariant =
    std::variant<ExprStmt, VarDeclStmt, BlockStmt, IfStmt, WhileStmt,
                 DoWhileStmt, ForStmt, ReturnStmt, FunctionDeclStmt,
                 ClassDeclStmt>;

struct Stmt {
  size_t line{1};
  size_t column{1};
  StmtVariant node;
};

struct Program {
  size_t line{1};
  size_t column{1};
  std::vector<StmtPtr> statements;
};

template <typename NodeType, typename... Args>
[[nodiscard]] ExprPtr makeExpression(size_t line, size_t column,
                                     Args &&...args) {
  return std::make_unique<Expr>(
      Expr{.line = line,
           .column = column,
           .node = NodeType{std::forward<Args>(args)...}});
}

template <typename NodeType, typename... Args>
[[nodiscard]] StmtPtr makeStatement(size_t line, size_t column,
                                    Args &&...args) {
  return std::make_unique<Stmt>(
      Stmt{.line = line,
           .column = column,
           .node = NodeType{std::forward<Args>(args)...}});
}

} // namespace zara::ast

using ProgramPtr = std::unique_ptr<zara::ast::Program>;

#endif // PARSER_AST_HPP
