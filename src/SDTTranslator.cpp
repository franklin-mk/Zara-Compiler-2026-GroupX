#include "SDT/SDTTranslator.hpp"

#include <algorithm>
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
  currentClass_.clear();
  classParents_.clear();
  freeOverloads_.clear();
  methodOverloads_.clear();
  overloadedNames_.clear();
  classFieldDecls_.clear();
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

namespace {

std::string joinTypes(const std::vector<std::string> &types,
                      const std::string &sep) {
  std::string out;
  for (std::size_t i = 0; i < types.size(); ++i) {
    if (i > 0) {
      out += sep;
    }
    out += types[i];
  }
  return out;
}

bool isSameType(const zara::semantic::Type &a, const zara::semantic::Type &b) {
  if (a.kind != b.kind) {
    return false;
  }
  if (a.kind == zara::semantic::TypeKind::Class) {
    return a.className == b.className;
  }
  if (a.kind == zara::semantic::TypeKind::Array ||
      a.kind == zara::semantic::TypeKind::Stack) {
    return a.elementTypeName == b.elementTypeName;
  }
  return true;
}

bool isAssignable(const std::unordered_map<std::string, std::string> &parents,
                  const zara::semantic::Type &target,
                  const zara::semantic::Type &source) {
  if (target.isUnknown() || source.isUnknown()) {
    return true;
  }
  if (isSameType(target, source)) {
    return true;
  }
  if (target.kind == zara::semantic::TypeKind::Class &&
      source.kind == zara::semantic::TypeKind::Class) {
    std::string current = source.className;
    for (std::size_t step = 0; step <= parents.size(); ++step) {
      if (current == target.className) {
        return true;
      }
      const auto it = parents.find(current);
      if (it == parents.end()) {
        break;
      }
      current = it->second;
    }
  }
  if (target.kind == zara::semantic::TypeKind::Float &&
      source.kind == zara::semantic::TypeKind::Int) {
    return true;
  }
  if ((target.kind == zara::semantic::TypeKind::Array ||
       target.kind == zara::semantic::TypeKind::Stack) &&
      (source.kind == zara::semantic::TypeKind::Array ||
       source.kind == zara::semantic::TypeKind::Stack)) {
    if (target.kind != source.kind && !source.isInitializerList) {
      return false;
    }
    if (source.elementTypeName.empty() || target.elementTypeName.empty()) {
      return true;
    }
    return isAssignable(parents,
                        zara::semantic::typeFromName(target.elementTypeName),
                        zara::semantic::typeFromName(source.elementTypeName));
  }
  return false;
}

int conversionCost(
    const std::unordered_map<std::string, std::string> &parents,
    const zara::semantic::Type &param, const zara::semantic::Type &arg) {
  if (param.isUnknown() || arg.isUnknown()) {
    return 0;
  }
  if (isSameType(param, arg)) {
    return 0;
  }
  if (!isAssignable(parents, param, arg)) {
    return -1;
  }
  if (param.kind == zara::semantic::TypeKind::Class &&
      arg.kind == zara::semantic::TypeKind::Class) {
    return 1;
  }
  if (param.kind == zara::semantic::TypeKind::Float &&
      arg.kind == zara::semantic::TypeKind::Int) {
    return 2;
  }
  if (param.kind == arg.kind &&
      (param.kind == zara::semantic::TypeKind::Array ||
       param.kind == zara::semantic::TypeKind::Stack)) {
    if (arg.elementTypeName.empty() || param.elementTypeName.empty()) {
      return 1;
    }
    return 1;
  }
  return 0;
}

} // namespace

void SDTTranslator::collectOverloads(const zara::ast::Program &program) {
  std::unordered_map<std::string, std::unordered_set<std::string>>
      freeSignatures;

  for (const auto &stmt : program.statements) {
    if (!stmt) {
      continue;
    }
    if (const auto *fn = std::get_if<zara::ast::FunctionDeclStmt>(&stmt->node)) {
      std::vector<std::string> paramTypes;
      for (const auto &p : fn->parameters) {
        paramTypes.push_back(p.typeName);
      }
      OverloadEntry entry;
      entry.paramTypeNames = paramTypes;
      for (const auto &t : paramTypes) {
        entry.paramTypes.push_back(zara::semantic::typeFromName(t));
      }
      entry.returnType = fn->returnType
                             ? zara::semantic::typeFromName(*fn->returnType)
                             : zara::semantic::Type::Void();
      freeOverloads_[fn->name].push_back(std::move(entry));
      freeSignatures[fn->name].insert(joinTypes(paramTypes, ","));
    } else if (const auto *cls =
                   std::get_if<zara::ast::ClassDeclStmt>(&stmt->node)) {
      for (const auto &field : cls->fields) {
        classFieldDecls_[cls->name].push_back(
            {field.name, field.typeName});
      }
      if (cls->baseClass) {
        classParents_[cls->name] = *cls->baseClass;
      }
      for (const auto &method : cls->methods) {
        std::vector<std::string> paramTypes;
        for (const auto &p : method.parameters) {
          paramTypes.push_back(p.typeName);
        }
        OverloadEntry entry;
        entry.paramTypeNames = paramTypes;
        for (const auto &t : paramTypes) {
          entry.paramTypes.push_back(zara::semantic::typeFromName(t));
        }
        entry.returnType =
            method.returnType
                ? zara::semantic::typeFromName(*method.returnType)
                : zara::semantic::Type::Void();
        entry.ownerClass = cls->name;
        methodOverloads_[cls->name + "." + method.name].push_back(
            std::move(entry));
      }
    }
  }

  for (const auto &[name, sigs] : freeSignatures) {
    if (sigs.size() > 1) {
      overloadedNames_.insert(name);
    }
  }
  for (auto &[key, entries] : methodOverloads_) {
    std::unordered_set<std::string> sigs;
    for (const auto &entry : entries) {
      sigs.insert(joinTypes(entry.paramTypeNames, ","));
    }
    if (sigs.size() > 1) {
      overloadedNames_.insert(key);
    }
  }

  for (auto &[name, entries] : freeOverloads_) {
    for (auto &entry : entries) {
      entry.symbol = overloadedNames_.contains(name)
                         ? (name + "$" + joinTypes(entry.paramTypeNames, "_"))
                         : name;
    }
  }
  for (auto &[key, entries] : methodOverloads_) {
    for (auto &entry : entries) {
      entry.symbol = overloadedNames_.contains(key)
                         ? (key + "$" + joinTypes(entry.paramTypeNames, "_"))
                         : key;
    }
  }
}

std::string SDTTranslator::symbolFor(
    const std::string &baseName,
    const std::vector<std::string> &paramTypeNames) const {
  return overloadedNames_.contains(baseName)
             ? (baseName + "$" + joinTypes(paramTypeNames, "_"))
             : baseName;
}

const SDTTranslator::OverloadEntry *SDTTranslator::selectOverload(
    const std::vector<const OverloadEntry *> &candidates,
    const std::vector<zara::semantic::Type> &argTypes) const {
  const OverloadEntry *best = nullptr;
  int bestCost = -1;
  for (const auto *candidate : candidates) {
    if (candidate->paramTypes.size() != argTypes.size()) {
      continue;
    }
    int cost = 0;
    bool viable = true;
    for (std::size_t i = 0; i < argTypes.size(); ++i) {
      const int c =
          conversionCost(classParents_, candidate->paramTypes[i], argTypes[i]);
      if (c < 0) {
        viable = false;
        break;
      }
      cost += c;
    }
    if (viable && (!best || cost < bestCost)) {
      best = candidate;
      bestCost = cost;
    }
  }
  return best;
}

std::vector<const SDTTranslator::OverloadEntry *>
SDTTranslator::visibleMethodOverloads(const std::string &className,
                                      const std::string &methodName) const {
  std::vector<const OverloadEntry *> out;
  std::unordered_set<std::string> visited;
  std::string current = className;
  for (std::size_t step = 0; step <= classParents_.size(); ++step) {
    if (!visited.insert(current).second) {
      break;
    }
    const auto it = methodOverloads_.find(current + "." + methodName);
    if (it != methodOverloads_.end()) {
      for (const auto &entry : it->second) {
        const std::string sig = joinTypes(entry.paramTypeNames, ",");
        bool hidden = false;
        for (const auto *existing : out) {
          if (joinTypes(existing->paramTypeNames, ",") == sig) {
            hidden = true;
            break;
          }
        }
        if (!hidden) {
          out.push_back(&entry);
        }
      }
    }
    const auto parent = classParents_.find(current);
    if (parent == classParents_.end()) {
      break;
    }
    current = parent->second;
  }
  return out;
}

zara::semantic::Type
SDTTranslator::fieldType(const std::string &className,
                         const std::string &fieldName) const {
  std::unordered_set<std::string> visited;
  std::string current = className;
  for (std::size_t step = 0; step <= classParents_.size(); ++step) {
    if (!visited.insert(current).second) {
      break;
    }
    const auto it = classFieldDecls_.find(current);
    if (it != classFieldDecls_.end()) {
      for (const auto &field : it->second) {
        if (field.name == fieldName) {
          return zara::semantic::typeFromName(field.typeName);
        }
      }
    }
    const auto parent = classParents_.find(current);
    if (parent == classParents_.end()) {
      break;
    }
    current = parent->second;
  }
  return zara::semantic::Type::Unknown();
}

std::string SDTTranslator::ownerOfField(const std::string &className,
                                        const std::string &fieldName) const {
  std::unordered_set<std::string> visited;
  std::string current = className;
  for (std::size_t step = 0; step <= classParents_.size(); ++step) {
    if (!visited.insert(current).second) {
      break;
    }
    const auto it = classFieldDecls_.find(current);
    if (it != classFieldDecls_.end()) {
      for (const auto &field : it->second) {
        if (field.name == fieldName) {
          return current;
        }
      }
    }
    const auto parent = classParents_.find(current);
    if (parent == classParents_.end()) {
      break;
    }
    current = parent->second;
  }
  return {};
}

bool SDTTranslator::isShadowedField(const std::string &className,
                                    const std::string &fieldName) const {
  if (className.empty() || fieldName.empty())
    return false;
  std::unordered_set<std::string> visited;
  std::string current = className;
  int count = 0;
  for (std::size_t step = 0; step <= classParents_.size(); ++step) {
    if (!visited.insert(current).second)
      break;
    const auto it = classFieldDecls_.find(current);
    if (it != classFieldDecls_.end()) {
      for (const auto &field : it->second) {
        if (field.name == fieldName) {
          ++count;
          if (count >= 2)
            return true;
        }
      }
    }
    const auto parent = classParents_.find(current);
    if (parent == classParents_.end())
      break;
    current = parent->second;
  }
  return false;
}

std::string SDTTranslator::qualifyField(const std::string &className,
                                        const std::string &fieldName) const {
  if (className.empty() || fieldName.empty())
    return fieldName;
  if (!isShadowedField(className, fieldName))
    return fieldName;
  const std::string owner = ownerOfField(className, fieldName);
  if (owner.empty())
    return fieldName;
  return owner + "." + fieldName;
}

std::vector<IRInstruction> SDTTranslator::translateStackInitializer(
    const std::string &stackPlace, const zara::ast::InitializerListExpr &list) {
  std::vector<IRInstruction> code;
  for (const auto &element : list.elements) {
    if (!element) {
      continue;
    }
    auto elem = translateExpr(*element);
    const std::string memberTemp = newTemp();
    const std::string callTemp = newTemp();
    appendCode(code, elem.code);
    code.push_back({"MEMBER_LOAD", stackPlace, "push", memberTemp});
    code.push_back({"PARAM", elem.place, "", ""});
    code.push_back({"CALL", memberTemp, "1", callTemp});
  }
  return code;
}

SynthesizedAttr SDTTranslator::translate(const zara::ast::Program &program) {
  reset();
  pushScope();
  collectOverloads(program);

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

  std::vector<std::string> paramTypeNames;
  std::string signature = fullName + "(";
  for (std::size_t i = 0; i < fn.parameters.size(); ++i) {
    if (i > 0) {
      signature += ", ";
    }
    signature += fn.parameters[i].typeName + " " + fn.parameters[i].name;
    paramTypeNames.push_back(fn.parameters[i].typeName);
  }
  signature += ")";

  const std::string symbol =
      symbolFor(classPrefix.empty() ? fn.name : fullName, paramTypeNames);
  const std::string prevClass = currentClass_;
  if (!classPrefix.empty()) {
    currentClass_ = classPrefix;
  }

  pushScope();
  for (const auto &param : fn.parameters) {
    declareVar(param.name, zara::semantic::typeFromName(param.typeName));
  }

  auto bodyAttr = translateBlock(fn.body);
  popScope();
  currentClass_ = prevClass;

  out.place = symbol;
  out.type = fn.returnType.has_value()
                 ? zara::semantic::typeFromName(*fn.returnType)
                 : zara::semantic::Type::Void();

  out.code.push_back({"FUNC_BEGIN", "", "",
                      symbol + signature.substr(signature.find('('))});
  appendCode(out.code, bodyAttr.code);
  out.code.push_back({"FUNC_END", "", "", symbol});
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
          out.type = lookupVar(node.name);
          if (out.type.isUnknown() && !currentClass_.empty()) {
            out.type = fieldType(currentClass_, node.name);
            if (!out.type.isUnknown()) {
              out.place = newTemp();
              out.code.push_back(
                  {"MEMBER_LOAD", "this", qualifyField(currentClass_, node.name),
                   out.place});
              return out;
            }
          }
          out.place = node.name;
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::ThisExpr>) {
          out.place = "this";
          out.type = currentClass_.empty()
                         ? zara::semantic::Type::Unknown()
                         : zara::semantic::Type::Class(currentClass_);
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::SuperExpr>) {
          out.place = "this";
          const auto parent = classParents_.find(currentClass_);
          out.type = parent == classParents_.end()
                         ? zara::semantic::Type::Unknown()
                         : zara::semantic::Type::Class(parent->second);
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
            if (lookupVar(id->name).isUnknown() && !currentClass_.empty() &&
                !fieldType(currentClass_, id->name).isUnknown()) {
              out.place = rhs.place;
              out.type = fieldType(currentClass_, id->name);
              out.code.push_back(
                  {"MEMBER_STORE", "this", qualifyField(currentClass_, id->name),
                   rhs.place});
            } else {
              out.place = id->name;
              out.type = lookupVar(id->name);
              out.code.push_back({"ASSIGN", rhs.place, "", id->name});
            }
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
                {"MEMBER_STORE", obj.place,
                 qualifyField(obj.type.kind == zara::semantic::TypeKind::Class
                                  ? obj.type.className
                                  : std::string{},
                              mem->member),
                 rhs.place});
          } else {
            auto lhs = translateExpr(*node.target);
            appendCode(out.code, lhs.code);
            out.place = lhs.place;
            out.type = lhs.type;
            out.code.push_back({"ASSIGN", rhs.place, "", lhs.place});
          }
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::CallExpr>) {
          // Resolve the callee shape before arguments so temp numbering and
          // instruction order match the basic SDT translation for simple calls.
          std::vector<IRInstruction> calleeCode;
          std::string directSymbol;
          std::string memberObj;
          std::string memberName;
          std::string memberTemp;
          std::string dynamicCallee;
          std::vector<const OverloadEntry *> candidates;
          std::string fallbackSymbol;

          if (node.callee &&
              std::holds_alternative<zara::ast::SuperExpr>(node.callee->node)) {
            const auto parent = classParents_.find(currentClass_);
            const std::string parentName =
                parent == classParents_.end() ? "" : parent->second;
            candidates = visibleMethodOverloads(parentName, "init");
            fallbackSymbol = parentName + ".init";
          } else if (node.callee) {
            if (const auto *id =
                    std::get_if<zara::ast::IdentifierExpr>(&node.callee->node)) {
              const auto freeIt = freeOverloads_.find(id->name);
              if (freeIt != freeOverloads_.end()) {
                for (const auto &entry : freeIt->second) {
                  candidates.push_back(&entry);
                }
                fallbackSymbol = id->name;
              } else if (!currentClass_.empty()) {
                candidates = visibleMethodOverloads(currentClass_, id->name);
                if (!candidates.empty()) {
                  memberObj = "this";
                  memberTemp = newTemp();
                  fallbackSymbol = candidates.front()->symbol;
                }
              }
            }
            if (memberTemp.empty() && candidates.empty()) {
              if (const auto *mem = std::get_if<zara::ast::MemberAccessExpr>(
                      &node.callee->node)) {
                auto obj = translateExpr(*mem->object);
                appendCode(calleeCode, obj.code);
                const std::string objClass = [&]() {
                  if (obj.type.kind == zara::semantic::TypeKind::Class &&
                      !obj.type.className.empty()) {
                    return obj.type.className;
                  }
                  if (mem->object &&
                      std::holds_alternative<zara::ast::IdentifierExpr>(
                          mem->object->node)) {
                    return lookupVar(std::get<zara::ast::IdentifierExpr>(
                                         mem->object->node)
                                         .name)
                        .className;
                  }
                  return std::string{};
                }();
                memberObj = obj.place;
                memberTemp = newTemp();
                memberName = mem->member;
                fallbackSymbol = objClass + "." + mem->member;
                if (!objClass.empty()) {
                  candidates =
                      visibleMethodOverloads(objClass, mem->member);
                }
              } else if (!directSymbol.empty() || fallbackSymbol.empty()) {
                auto callee = translateExpr(*node.callee);
                appendCode(calleeCode, callee.code);
                dynamicCallee = callee.place;
              }
            }
          }

          std::vector<SynthesizedAttr> args;
          args.reserve(node.arguments.size());
          std::vector<zara::semantic::Type> argTypes;
          for (const auto &arg : node.arguments) {
            auto argAttr = translateExpr(*arg);
            appendCode(out.code, argAttr.code);
            argTypes.push_back(argAttr.type);
            args.push_back(std::move(argAttr));
          }

          const OverloadEntry *chosen = selectOverload(candidates, argTypes);
          if (chosen) {
            out.type = chosen->returnType;
          }
          if (!memberTemp.empty()) {
            memberName =
                (chosen ? chosen->symbol : fallbackSymbol)
                    .substr((chosen ? chosen->symbol : fallbackSymbol).rfind('.') +
                            1);
            if (memberName.empty()) {
              memberName = "init";
            }
            directSymbol.clear();
          } else if (chosen) {
            directSymbol = chosen->symbol;
          } else {
            directSymbol = fallbackSymbol;
          }

          appendCode(out.code, calleeCode);
          if (!memberTemp.empty()) {
            out.code.push_back(
                {"MEMBER_LOAD", memberObj, memberName, memberTemp});
          }
          for (const auto &arg : args) {
            out.code.push_back({"PARAM", arg.place, "", ""});
          }
          out.place = newTemp();
          if (!memberTemp.empty()) {
            out.code.push_back(
                {"CALL", memberTemp, std::to_string(args.size()), out.place});
          } else if (!directSymbol.empty()) {
            out.code.push_back(
                {"CALL", directSymbol, std::to_string(args.size()), out.place});
          } else {
            out.code.push_back({"CALL", dynamicCallee,
                                std::to_string(args.size()), out.place});
          }
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::MemberAccessExpr>) {
          auto obj = translateExpr(*node.object);
          appendCode(out.code, obj.code);
          out.place = newTemp();
          out.type = obj.type.kind == zara::semantic::TypeKind::Class
                         ? fieldType(obj.type.className, node.member)
                         : zara::semantic::Type::Unknown();
          out.code.push_back({"MEMBER_LOAD", obj.place,
                             qualifyField(obj.type.kind ==
                                                 zara::semantic::TypeKind::Class
                                             ? obj.type.className
                                             : std::string{},
                                         node.member),
                             out.place});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::IndexExpr>) {
          auto arr = translateExpr(*node.array);
          auto idx = translateExpr(*node.index);
          appendCode(out.code, arr.code);
          appendCode(out.code, idx.code);
          out.place = newTemp();
          out.type = arr.type.kind == zara::semantic::TypeKind::Array &&
                             !arr.type.elementTypeName.empty()
                         ? zara::semantic::typeFromName(arr.type.elementTypeName)
                         : zara::semantic::Type::Unknown();
          out.code.push_back({"INDEX_LOAD", arr.place, idx.place, out.place});
          return out;
        } else if constexpr (std::is_same_v<T, zara::ast::NewExpr>) {
          if (node.isArrayAllocation) {
            auto size = translateExpr(*node.arraySize);
            appendCode(out.code, size.code);
            out.place = newTemp();
            out.type = zara::semantic::Type::Array(node.typeName);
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
            out.type = node.typeName == "stack"
                           ? zara::semantic::Type::Stack()
                           : zara::semantic::Type::Class(node.typeName);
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
          out.type = zara::semantic::Type::Array("", true);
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
            if (varType.kind == zara::semantic::TypeKind::Stack &&
                std::holds_alternative<zara::ast::InitializerListExpr>(
                    node.initializer->node)) {
              const std::string temp = newTemp();
              out.code.push_back({"NEW_OBJ", "stack", "0", temp});
              out.code.push_back({"ASSIGN", temp, "", node.name});
              appendCode(out.code, translateStackInitializer(
                                      node.name,
                                      std::get<zara::ast::InitializerListExpr>(
                                          node.initializer->node)));
            } else {
              auto init = translateExpr(*node.initializer);
              appendCode(out.code, init.code);
              out.code.push_back({"ASSIGN", init.place, "", node.name});
            }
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
          // Field initializers run at the start of every constructor declared
          // by this class.
          std::vector<IRInstruction> fieldInitCode;
          const std::string prevClass = currentClass_;
          currentClass_ = node.name;
          for (const auto &field : node.fields) {
            if (!field.initializer) {
              continue;
            }
            auto init = translateExpr(*field.initializer);
            appendCode(fieldInitCode, init.code);
            fieldInitCode.push_back(
                {"MEMBER_STORE", "this", qualifyField(currentClass_, field.name),
                 init.place});
          }
          currentClass_ = prevClass;

          bool hasInit = false;
          for (const auto &method : node.methods) {
            auto methodAttr = translateFunction(method, node.name);
            if (method.name == "init" && !fieldInitCode.empty()) {
              const auto beginPos = std::find_if(
                  methodAttr.code.begin(), methodAttr.code.end(),
                  [](const IRInstruction &i) { return i.op == "FUNC_BEGIN"; });
              if (beginPos != methodAttr.code.end()) {
                methodAttr.code.insert(beginPos + 1, fieldInitCode.begin(),
                                       fieldInitCode.end());
              }
            }
            if (method.name == "init") {
              hasInit = true;
            }
            appendCode(out.code, methodAttr.code);
          }
          if (!hasInit && !fieldInitCode.empty()) {
            const std::string signature = node.name + ".init()";
            out.code.push_back({"FUNC_BEGIN", "", "", signature});
            appendCode(out.code, fieldInitCode);
            out.code.push_back({"FUNC_END", "", "", node.name + ".init"});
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
