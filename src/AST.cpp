#include "Parser/AST.hpp"

namespace zara::ast {

std::string_view operatorToString(OperatorType operatorType) noexcept {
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

std::string_view literalKindToString(LiteralKind literalKind) noexcept {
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

} // namespace zara::ast
