#include "SDT/SDTTranslator.hpp"

#include <sstream>
#include <utility>
#include <variant>

namespace zara::sdt {

std::string IRInstruction::toString() const {
  if (op == "LABEL") {
    return result + ":";
  }
  if (op == "GOTO") {
    return "goto " + result;
  }
  if (op == "IF_FALSE") {
    return "ifFalse " + arg1 + " goto " + result;
  }
  if (op == "IF_TRUE") {
    return "ifTrue " + arg1 + " goto " + result;
  }
  if (op == "ASSIGN") {
    return result + " = " + arg1;
  }
  if (op == "UNARY") {
    return result + " = " + arg1 + arg2;
  }
  if (op == "FUNC_BEGIN") {
    return "begin_func " + result;
  }
  if (op == "FUNC_END") {
    return "end_func " + result;
  }
  if (op == "PARAM") {
    return "param " + arg1;
  }
  if (op == "CALL") {
    return result.empty() ? ("call " + arg1 + ", " + arg2)
                          : (result + " = call " + arg1 + ", " + arg2);
  }
  if (op == "RETURN") {
    return arg1.empty() ? "return" : ("return " + arg1);
  }
  if (op == "INDEX_LOAD") {
    return result + " = " + arg1 + "[" + arg2 + "]";
  }
  if (op == "INDEX_STORE") {
    return arg1 + "[" + arg2 + "] = " + result;
  }
  if (op == "MEMBER_LOAD") {
    return result + " = " + arg1 + "." + arg2;
  }
  if (op == "MEMBER_STORE") {
    return arg1 + "." + arg2 + " = " + result;
  }
  if (op == "NEW_OBJ") {
    return result + " = new " + arg1 + "(" + arg2 + ")";
  }
  if (op == "NEW_ARR") {
    return result + " = new " + arg1 + "[" + arg2 + "]";
  }
  return result + " = " + arg1 + " " + op + " " + arg2;
}

void SDTTranslator::reset() {
  tempCounter_ = 0;
  labelCounter_ = 0;
  scopes_.clear();
  instructions_.clear();
}

std::string SDTTranslator::newTemp() {
  return "t" + std::to_string(tempCounter_++);
}

std::string SDTTranslator::newLabel(const std::string &prefix) {
  return prefix + std::to_string(labelCounter_++);
}

void SDTTranslator::appendCode(std::vector<IRInstruction> &dest,
                               const std::vector<IRInstruction> &src) {
  dest.insert(dest.end(), src.begin(), src.end());
}

void SDTTranslator::pushScope() { scopes_.emplace_back(); }

void SDTTranslator::popScope() {
  if (!scopes_.empty()) {
    scopes_.pop_back();
  }
}

void SDTTranslator::declareVar(const std::string &name,
                               const zara::semantic::Type &type) {
  if (scopes_.empty()) {
    pushScope();
  }
  scopes_.back()[name] = type;
}

zara::semantic::Type SDTTranslator::lookupVar(const std::string &name) const {
  for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
    if (auto found = it->find(name); found != it->end()) {
      return found->second;
    }
  }
  return zara::semantic::Type::Unknown();
}

SynthesizedAttr SDTTranslator::translate(const zara::ast::Program &program) {
  reset();
  pushScope();

  SynthesizedAttr root;
  for (const auto &stmt : program.statements) {
    if (!stmt) {
      continue;
    }
    auto stmtAttr = translateStmt(*stmt);
    appendCode(root.code, stmtAttr.code);
  }

  popScope();
  instructions_ = root.code;
  return root;
}

SynthesizedAttr SDTTranslator::translateBlock(const zara::ast::BlockStmt &block) {
  pushScope();
  SynthesizedAttr out;
  for (const auto &stmt : block.statements) {
    if (!stmt) {
      continue;
    }
    auto stmtAttr = translateStmt(*stmt);
    appendCode(out.code, stmtAttr.code);
  }
  popScope();
  return out;
}

SynthesizedAttr
SDTTranslator::translateFunction(const zara::ast::FunctionDeclStmt &fn,
                                 const std::string &classPrefix) {
  SynthesizedAttr out;
  const std::string fullName =
      classPrefix.empty() ? fn.name : (classPrefix + "." + fn.name);

  std::string signature = fullName + "(";
  for (std::size_t i = 0; i < fn.parameters.size(); ++i) {
    if (i > 0) {
      signature += ", ";
    }
    signature += fn.parameters[i].typeName + " " + fn.parameters[i].name;
  }
  signature += ")";

  pushScope();
  for (const auto &param : fn.parameters) {
    declareVar(param.name, zara::semantic::typeFromName(param.typeName));
  }

  auto bodyAttr = translateBlock(fn.body);
  popScope();

  out.place = fullName;
  out.type = fn.returnType.has_value()
                 ? zara::semantic::typeFromName(*fn.returnType)
                 : zara::semantic::Type::Void();

  out.code.push_back({"FUNC_BEGIN", "", "", signature});
  appendCode(out.code, bodyAttr.code);
  out.code.push_back({"FUNC_END", "", "", fullName});
  return out;
}

SynthesizedAttr SDTTranslator::translateExpr(const zara::ast::Expr &expr) {
  return std::visit(
      [this](const auto &node) -> SynthesizedAttr {
        using T = std::decay_t<decltype(node)>;
        SynthesizedAttr out;

        if constexpr (std::is_same_v<T, zara::ast::LiteralExpr>) {
          out.place = node.kind == zara::ast::LiteralKind::STRING
                          ? ("\"" + node.value + "\"")
                          : node.value;
          switch (node.kind) {
          case zara::ast::LiteralKind::INT:
            out.type = zara::semantic::Type::Int();
            break;
          case zara::ast::LiteralKind::FLOAT:
            out.type = zara::semantic::Type::Float();
            break;
          case zara::ast::LiteralKind::STRING:
            out.type = zara::semantic::Type::String();
            break;
          case zara::ast::LiteralKind::BOOL:
            out.type = zara::semantic::Type::Bool();
            break;
          }
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::IdentifierExpr>) {
          out.place = node.name;
          out.type = lookupVar(node.name);
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::ThisExpr>) {
          out.place = "this";
          out.type = zara::semantic::Type::Unknown();
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::SuperExpr>) {
          out.place = "this";
          out.type = zara::semantic::Type::Unknown();
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::UnaryExpr>) {
          auto operand = translateExpr(*node.operand);
          out.place = newTemp();
          out.type = operand.type;
          appendCode(out.code, operand.code);
          out.code.push_back(
              {"UNARY",
               std::string(zara::ast::operatorToString(node.operatorType)),
               operand.place, out.place});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::BinaryExpr>) {
          auto left = translateExpr(*node.left);
          auto right = translateExpr(*node.right);
          out.place = newTemp();

          if (node.operatorType == zara::ast::OperatorType::GREATERTHAN ||
              node.operatorType == zara::ast::OperatorType::GREATEREQUAL ||
              node.operatorType == zara::ast::OperatorType::LESSTHAN ||
              node.operatorType == zara::ast::OperatorType::LESSEQUAL ||
              node.operatorType == zara::ast::OperatorType::EQUAL ||
              node.operatorType == zara::ast::OperatorType::NOTEQUAL ||
              node.operatorType == zara::ast::OperatorType::AND ||
              node.operatorType == zara::ast::OperatorType::OR) {
            out.type = zara::semantic::Type::Bool();
          } else if (left.type.kind == zara::semantic::TypeKind::Float ||
                     right.type.kind == zara::semantic::TypeKind::Float) {
            out.type = zara::semantic::Type::Float();
          } else {
            out.type = left.type;
          }

          appendCode(out.code, left.code);
          appendCode(out.code, right.code);
          out.code.push_back(
              {std::string(zara::ast::operatorToString(node.operatorType)),
               left.place, right.place, out.place});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::AssignExpr>) {
          auto rhs = translateExpr(*node.value);
          appendCode(out.code, rhs.code);

          if (const auto *id =
                  std::get_if<zara::ast::IdentifierExpr>(&node.target->node)) {
            out.place = id->name;
            out.type = lookupVar(id->name);
            out.code.push_back({"ASSIGN", rhs.place, "", id->name});
          } else if (const auto *idx =
                         std::get_if<zara::ast::IndexExpr>(&node.target->node)) {
            auto arr = translateExpr(*idx->array);
            auto index = translateExpr(*idx->index);
            appendCode(out.code, arr.code);
            appendCode(out.code, index.code);
            out.place = rhs.place;
            out.type = rhs.type;
            out.code.push_back(
                {"INDEX_STORE", arr.place, index.place, rhs.place});
          } else if (const auto *mem = std::get_if<zara::ast::MemberAccessExpr>(
                         &node.target->node)) {
            auto obj = translateExpr(*mem->object);
            appendCode(out.code, obj.code);
            out.place = rhs.place;
            out.type = rhs.type;
            out.code.push_back(
                {"MEMBER_STORE", obj.place, mem->member, rhs.place});
          } else {
            auto lhs = translateExpr(*node.target);
            appendCode(out.code, lhs.code);
            out.place = lhs.place;
            out.type = lhs.type;
            out.code.push_back({"ASSIGN", rhs.place, "", lhs.place});
          }
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::CallExpr>) {
          auto callee = translateExpr(*node.callee);
          appendCode(out.code, callee.code);

          std::vector<SynthesizedAttr> args;
          args.reserve(node.arguments.size());
          for (const auto &arg : node.arguments) {
            auto argAttr = translateExpr(*arg);
            appendCode(out.code, argAttr.code);
            args.push_back(std::move(argAttr));
          }
          for (const auto &arg : args) {
            out.code.push_back({"PARAM", arg.place, "", ""});
          }
          out.place = newTemp();
          out.type = zara::semantic::Type::Unknown();
          out.code.push_back({"CALL", callee.place,
                              std::to_string(args.size()), out.place});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::MemberAccessExpr>) {
          auto obj = translateExpr(*node.object);
          appendCode(out.code, obj.code);
          out.place = newTemp();
          out.type = zara::semantic::Type::Unknown();
          out.code.push_back({"MEMBER_LOAD", obj.place, node.member, out.place});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::IndexExpr>) {
          auto arr = translateExpr(*node.array);
          auto idx = translateExpr(*node.index);
          appendCode(out.code, arr.code);
          appendCode(out.code, idx.code);
          out.place = newTemp();
          out.type = zara::semantic::Type::Unknown();
          out.code.push_back({"INDEX_LOAD", arr.place, idx.place, out.place});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::NewExpr>) {
          if (node.isArrayAllocation) {
            auto size = translateExpr(*node.arraySize);
            appendCode(out.code, size.code);
            out.place = newTemp();
            out.type = zara::semantic::Type::Array();
            out.code.push_back(
                {"NEW_ARR", node.typeName, size.place, out.place});
          } else {
            std::vector<SynthesizedAttr> args;
            for (const auto &arg : node.arguments) {
              auto argAttr = translateExpr(*arg);
              appendCode(out.code, argAttr.code);
              args.push_back(std::move(argAttr));
            }
            for (const auto &arg : args) {
              out.code.push_back({"PARAM", arg.place, "", ""});
            }
            out.place = newTemp();
            out.type = zara::semantic::Type::Class(node.typeName);
            out.code.push_back({"NEW_OBJ", node.typeName,
                                std::to_string(args.size()), out.place});
          }
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::InitializerListExpr>) {
          std::string list = "{";
          for (std::size_t i = 0; i < node.elements.size(); ++i) {
            auto elem = translateExpr(*node.elements[i]);
            appendCode(out.code, elem.code);
            if (i > 0) {
              list += ", ";
            }
            list += elem.place;
          }
          list += "}";
          out.place = newTemp();
          out.type = zara::semantic::Type::Array();
          out.code.push_back({"ASSIGN", list, "", out.place});
          return out;
        }
      },
      expr.node);
}

SynthesizedAttr SDTTranslator::translateStmt(const zara::ast::Stmt &stmt) {
  return std::visit(
      [this](const auto &node) -> SynthesizedAttr {
        using T = std::decay_t<decltype(node)>;
        SynthesizedAttr out;

        if constexpr (std::is_same_v<T, zara::ast::ExprStmt>) {
          if (node.expression) {
            return translateExpr(*node.expression);
          }
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::VarDeclStmt>) {
          const auto varType = zara::semantic::typeFromName(node.typeName);
          declareVar(node.name, varType);
          out.place = node.name;
          out.type = varType;
          if (node.initializer) {
            auto init = translateExpr(*node.initializer);
            appendCode(out.code, init.code);
            out.code.push_back({"ASSIGN", init.place, "", node.name});
          }
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::BlockStmt>) {
          return translateBlock(node);
        } else if constexpr (std::is_same_v<T, zara::ast::IfStmt>) {
          auto cond = translateExpr(*node.condition);
          auto thenAttr = node.thenBranch ? translateStmt(*node.thenBranch)
                                          : SynthesizedAttr{};
          auto elseAttr = node.elseBranch ? translateStmt(*node.elseBranch)
                                          : SynthesizedAttr{};

          const std::string lElse = newLabel("L_else_");
          const std::string lEnd = newLabel("L_end_");

          appendCode(out.code, cond.code);
          out.code.push_back(
              {"IF_FALSE", cond.place, "",
               elseAttr.code.empty() ? lEnd : lElse});
          appendCode(out.code, thenAttr.code);

          if (!elseAttr.code.empty()) {
            out.code.push_back({"GOTO", "", "", lEnd});
            out.code.push_back({"LABEL", "", "", lElse});
            appendCode(out.code, elseAttr.code);
          }

          out.code.push_back({"LABEL", "", "", lEnd});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::WhileStmt>) {
          auto cond = translateExpr(*node.condition);
          auto body = node.body ? translateStmt(*node.body) : SynthesizedAttr{};

          const std::string lStart = newLabel("L_while_");
          const std::string lEnd = newLabel("L_while_end_");

          out.code.push_back({"LABEL", "", "", lStart});
          appendCode(out.code, cond.code);
          out.code.push_back({"IF_FALSE", cond.place, "", lEnd});
          appendCode(out.code, body.code);
          out.code.push_back({"GOTO", "", "", lStart});
          out.code.push_back({"LABEL", "", "", lEnd});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::DoWhileStmt>) {
          auto body = node.body ? translateStmt(*node.body) : SynthesizedAttr{};
          auto cond = translateExpr(*node.condition);

          const std::string lStart = newLabel("L_do_");

          out.code.push_back({"LABEL", "", "", lStart});
          appendCode(out.code, body.code);
          appendCode(out.code, cond.code);
          out.code.push_back({"IF_TRUE", cond.place, "", lStart});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::ForStmt>) {
          pushScope();
          auto init =
              node.initializer ? translateStmt(*node.initializer) : SynthesizedAttr{};
          auto cond =
              node.condition ? translateExpr(*node.condition) : SynthesizedAttr{};
          auto body = node.body ? translateStmt(*node.body) : SynthesizedAttr{};
          auto update =
              node.update ? translateExpr(*node.update) : SynthesizedAttr{};
          popScope();

          const std::string lCond = newLabel("L_for_cond_");
          const std::string lEnd = newLabel("L_for_end_");

          appendCode(out.code, init.code);
          out.code.push_back({"LABEL", "", "", lCond});
          if (node.condition) {
            appendCode(out.code, cond.code);
            out.code.push_back({"IF_FALSE", cond.place, "", lEnd});
          }
          appendCode(out.code, body.code);
          appendCode(out.code, update.code);
          out.code.push_back({"GOTO", "", "", lCond});
          out.code.push_back({"LABEL", "", "", lEnd});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::ReturnStmt>) {
          if (node.value) {
            auto val = translateExpr(*node.value);
            out.type = val.type;
            appendCode(out.code, val.code);
            out.code.push_back({"RETURN", val.place, "", ""});
          } else {
            out.type = zara::semantic::Type::Void();
            out.code.push_back({"RETURN", "", "", ""});
          }
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::FunctionDeclStmt>) {
          return translateFunction(node);
        } else if constexpr (std::is_same_v<T, zara::ast::ClassDeclStmt>) {
          for (const auto &method : node.methods) {
            auto methodAttr = translateFunction(method, node.name);
            appendCode(out.code, methodAttr.code);
          }
          return out;
        }
      },
      stmt.node);
}

std::string SDTTranslator::dump(const SynthesizedAttr &root) const {
  std::ostringstream oss;
  for (const auto &instr : root.code) {
    oss << instr.toString() << '\n';
  }
  return oss.str();
}

} // namespace zara::sdt
