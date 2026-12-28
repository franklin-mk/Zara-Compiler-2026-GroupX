#include "CodeGen/TACInterpreter.hpp"

#include <cctype>
#include <sstream>
#include <stdexcept>

namespace zara::codegen {

void TACInterpreter::reset() {
  globals_.clear();
  functions_.clear();
  labels_.clear();
  arrays_.clear();
  objects_.clear();
  memberRefs_.clear();
  classParents_.clear();
  callStack_.clear();
  paramQueue_.clear();
  nextObjectId_ = 0;
}

bool TACInterpreter::hasVar(const std::string &name) const {
  if (!callStack_.empty() && callStack_.back().locals.contains(name)) {
    return true;
  }
  return globals_.contains(name);
}

Value TACInterpreter::getVar(const std::string &name) const {
  if (!callStack_.empty()) {
    if (auto it = callStack_.back().locals.find(name);
        it != callStack_.back().locals.end()) {
      return it->second;
    }
  }
  if (auto it = globals_.find(name); it != globals_.end()) {
    return it->second;
  }
  throw std::runtime_error("TACInterpreter: undefined variable '" + name + "'");
}

std::optional<int64_t> TACInterpreter::getInt(const std::string &name) const {
  if (!hasVar(name)) {
    return std::nullopt;
  }
  const Value v = getVar(name);
  if (const auto *i = std::get_if<int64_t>(&v)) {
    return *i;
  }
  return std::nullopt;
}

std::optional<double> TACInterpreter::getFloat(const std::string &name) const {
  if (!hasVar(name)) {
    return std::nullopt;
  }
  const Value v = getVar(name);
  if (const auto *d = std::get_if<double>(&v)) {
    return *d;
  }
  if (const auto *i = std::get_if<int64_t>(&v)) {
    return static_cast<double>(*i);
  }
  return std::nullopt;
}

std::optional<bool> TACInterpreter::getBool(const std::string &name) const {
  if (!hasVar(name)) {
    return std::nullopt;
  }
  const Value v = getVar(name);
  if (const auto *b = std::get_if<bool>(&v)) {
    return *b;
  }
  return std::nullopt;
}

std::optional<std::string>
TACInterpreter::getString(const std::string &name) const {
  if (!hasVar(name)) {
    return std::nullopt;
  }
  const Value v = getVar(name);
  if (const auto *s = std::get_if<std::string>(&v)) {
    return *s;
  }
  return std::nullopt;
}

bool TACInterpreter::toBool(const Value &val) {
  if (const auto *b = std::get_if<bool>(&val)) {
    return *b;
  }
  if (const auto *i = std::get_if<int64_t>(&val)) {
    return *i != 0;
  }
  if (const auto *d = std::get_if<double>(&val)) {
    return *d != 0.0;
  }
  if (const auto *s = std::get_if<std::string>(&val)) {
    return !s->empty();
  }
  return false;
}

double TACInterpreter::toDouble(const Value &val) {
  if (const auto *d = std::get_if<double>(&val)) {
    return *d;
  }
  if (const auto *i = std::get_if<int64_t>(&val)) {
    return static_cast<double>(*i);
  }
  if (const auto *b = std::get_if<bool>(&val)) {
    return *b ? 1.0 : 0.0;
  }
  throw std::runtime_error("TACInterpreter: value is not numeric");
}

bool TACInterpreter::isFloat(const Value &val) {
  return std::holds_alternative<double>(val);
}

Value TACInterpreter::resolveValue(const std::string &operand) const {
  if (operand.empty()) {
    return int64_t{0};
  }
  if (operand == "true") {
    return true;
  }
  if (operand == "false") {
    return false;
  }
  if (operand.size() >= 2 && operand.front() == '"' && operand.back() == '"') {
    return operand.substr(1, operand.size() - 2);
  }
  // Check integer or float literal
  const char first = operand.front();
  if (std::isdigit(static_cast<unsigned char>(first)) ||
      (first == '-' && operand.size() > 1 &&
       std::isdigit(static_cast<unsigned char>(operand[1])))) {
    if (operand.find('.') != std::string::npos) {
      return std::stod(operand);
    }
    return static_cast<int64_t>(std::stoll(operand));
  }
  // Variable lookup (locals shadow globals)
  if (hasVar(operand)) {
    return getVar(operand);
  }
  return operand;
}

void TACInterpreter::setValue(const std::string &name, const Value &val) {
  if (!callStack_.empty()) {
    callStack_.back().locals[name] = val;
  } else {
    globals_[name] = val;
  }
}

Value TACInterpreter::evalUnary(const std::string &op, const Value &val) {
  if (op == "-") {
    if (isFloat(val)) {
      return -std::get<double>(val);
    }
    return -std::get<int64_t>(val);
  }
  if (op == "+") {
    return val;
  }
  if (op == "!") {
    return !toBool(val);
  }
  throw std::runtime_error("TACInterpreter: unsupported unary op '" + op + "'");
}

Value TACInterpreter::evalBinary(const std::string &op, const Value &lhs,
                                 const Value &rhs) {
  if (op == "&&") {
    return toBool(lhs) && toBool(rhs);
  }
  if (op == "||") {
    return toBool(lhs) || toBool(rhs);
  }
  if (op == "==") {
    if (std::holds_alternative<std::string>(lhs) &&
        std::holds_alternative<std::string>(rhs)) {
      return std::get<std::string>(lhs) == std::get<std::string>(rhs);
    }
    if (std::holds_alternative<bool>(lhs) &&
        std::holds_alternative<bool>(rhs)) {
      return std::get<bool>(lhs) == std::get<bool>(rhs);
    }
    return toDouble(lhs) == toDouble(rhs);
  }
  if (op == "!=") {
    if (std::holds_alternative<std::string>(lhs) &&
        std::holds_alternative<std::string>(rhs)) {
      return std::get<std::string>(lhs) != std::get<std::string>(rhs);
    }
    if (std::holds_alternative<bool>(lhs) &&
        std::holds_alternative<bool>(rhs)) {
      return std::get<bool>(lhs) != std::get<bool>(rhs);
    }
    return toDouble(lhs) != toDouble(rhs);
  }
  if (op == "<") {
    return toDouble(lhs) < toDouble(rhs);
  }
  if (op == "<=") {
    return toDouble(lhs) <= toDouble(rhs);
  }
  if (op == ">") {
    return toDouble(lhs) > toDouble(rhs);
  }
  if (op == ">=") {
    return toDouble(lhs) >= toDouble(rhs);
  }

  const bool useFloat = isFloat(lhs) || isFloat(rhs);
  if (op == "+") {
    if (useFloat) {
      return toDouble(lhs) + toDouble(rhs);
    }
    return std::get<int64_t>(lhs) + std::get<int64_t>(rhs);
  }
  if (op == "-") {
    if (useFloat) {
      return toDouble(lhs) - toDouble(rhs);
    }
    return std::get<int64_t>(lhs) - std::get<int64_t>(rhs);
  }
  if (op == "*") {
    if (useFloat) {
      return toDouble(lhs) * toDouble(rhs);
    }
    return std::get<int64_t>(lhs) * std::get<int64_t>(rhs);
  }
  if (op == "/") {
    const double denom = toDouble(rhs);
    if (denom == 0.0) {
      throw std::runtime_error("TACInterpreter: division by zero");
    }
    if (useFloat) {
      return toDouble(lhs) / denom;
    }
    return std::get<int64_t>(lhs) / std::get<int64_t>(rhs);
  }
  throw std::runtime_error("TACInterpreter: unsupported binary op '" + op +
                           "'");
}

std::string TACInterpreter::parseFuncName(const std::string &signature) {
  const auto paren = signature.find('(');
  return paren == std::string::npos ? signature : signature.substr(0, paren);
}

std::string TACInterpreter::findMethod(const std::string &className,
                                       const std::string &method) const {
  std::string current = className;
  for (std::size_t step = 0; step <= classParents_.size(); ++step) {
    const std::string candidate = current + "." + method;
    if (functions_.contains(candidate)) {
      return candidate;
    }
    const auto parent = classParents_.find(current);
    if (parent == classParents_.end()) {
      return {};
    }
    current = parent->second;
  }
  return {};
}

std::vector<std::string>
TACInterpreter::parseParamNames(const std::string &signature) {
  std::vector<std::string> names;
  const auto open = signature.find('(');
  const auto close = signature.find(')');
  if (open == std::string::npos || close == std::string::npos ||
      close <= open + 1) {
    return names;
  }
  std::istringstream iss(signature.substr(open + 1, close - open - 1));
  std::string item;
  while (std::getline(iss, item, ',')) {
    const auto first = item.find_first_not_of(" \t");
    const auto last = item.find_last_not_of(" \t");
    if (first == std::string::npos) {
      continue;
    }
    const std::string trimmed = item.substr(first, last - first + 1);
    const auto lastSpace = trimmed.find_last_of(" \t");
    if (lastSpace != std::string::npos) {
      names.push_back(trimmed.substr(lastSpace + 1));
    } else {
      names.push_back(trimmed);
    }
  }
  return names;
}

namespace {

std::vector<std::string> parseParamTypes(const std::string &signature) {
  std::vector<std::string> types;
  const auto open = signature.find('(');
  const auto close = signature.find(')');
  if (open == std::string::npos || close == std::string::npos ||
      close <= open + 1) {
    return types;
  }
  std::istringstream iss(signature.substr(open + 1, close - open - 1));
  std::string item;
  while (std::getline(iss, item, ',')) {
    const auto first = item.find_first_not_of(" \t");
    const auto last = item.find_last_not_of(" \t");
    if (first == std::string::npos) {
      continue;
    }
    const std::string trimmed = item.substr(first, last - first + 1);
    const auto lastSpace = trimmed.find_last_of(" \t");
    if (lastSpace != std::string::npos) {
      types.push_back(trimmed.substr(0, lastSpace));
    } else {
      types.push_back(trimmed);
    }
  }
  return types;
}

} // namespace

std::string TACInterpreter::findOverload(const std::string &className,
                                         const std::string &baseName,
                                         const std::vector<Value> &args) const {
  const std::string prefix = className + "." + baseName;
  const auto argCost = [&](const std::string &paramType,
                           const Value &arg) -> int {
    if (std::holds_alternative<int64_t>(arg)) {
      if (paramType == "int")
        return 0;
      if (paramType == "float")
        return 2;
      return -1;
    }
    if (std::holds_alternative<double>(arg)) {
      return paramType == "float" ? 0 : -1;
    }
    if (std::holds_alternative<bool>(arg)) {
      return paramType == "bool" ? 0 : -1;
    }
    const std::string handle = std::get<std::string>(arg);
    if (const auto obj = objects_.find(handle); obj != objects_.end()) {
      if (paramType == "stack" && obj->second.className == "stack")
        return 0;
      if (paramType == obj->second.className)
        return 0;
      std::string current = obj->second.className;
      for (std::size_t step = 1; step <= classParents_.size(); ++step) {
        const auto parent = classParents_.find(current);
        if (parent == classParents_.end())
          break;
        current = parent->second;
        if (paramType == current)
          return static_cast<int>(step);
      }
      return -1;
    }
    if (arrays_.contains(handle)) {
      if (paramType == "array" || paramType.ends_with("[]"))
        return 1;
      return -1;
    }
    return paramType == "string" ? 0 : -1;
  };

  const FunctionInfo *best = nullptr;
  int bestCost = -1;
  for (const auto &[name, info] : functions_) {
    if (!name.starts_with(prefix))
      continue;
    if (name.size() > prefix.size() && name[prefix.size()] != '$')
      continue;
    if (info.params.size() != args.size())
      continue;
    int cost = 0;
    bool viable = true;
    for (std::size_t i = 0; i < args.size(); ++i) {
      const int c =
          i < info.paramTypes.size() ? argCost(info.paramTypes[i], args[i]) : 0;
      if (c < 0) {
        viable = false;
        break;
      }
      cost += c;
    }
    if (viable && (!best || cost < bestCost)) {
      best = &info;
      bestCost = cost;
    }
  }
  return best ? best->name : std::string{};
}

std::optional<Value> TACInterpreter::execute(
    const std::vector<zara::sdt::IRInstruction> &code,
    const std::unordered_map<std::string, std::string> &classParents) {
  reset();
  classParents_ = classParents;

  // Pass 1: index labels and function boundaries
  for (std::size_t i = 0; i < code.size(); ++i) {
    const auto &ins = code[i];
    if (ins.op == "LABEL") {
      labels_[ins.result] = i;
    } else if (ins.op == "FUNC_BEGIN") {
      FunctionInfo info;
      info.name = parseFuncName(ins.result);
      info.paramTypes = parseParamTypes(ins.result);
      info.params = parseParamNames(ins.result);
      info.startIp = i + 1;
      functions_[info.name] = std::move(info);
    } else if (ins.op == "FUNC_END") {
      if (auto it = functions_.find(ins.result); it != functions_.end()) {
        it->second.endIp = i;
      }
    }
  }

  // Pass 2: execute top-level instructions (skipping function bodies until
  // called)
  const auto takeArgs = [&](std::size_t argc) -> std::vector<Value> {
    std::vector<Value> args;
    if (paramQueue_.size() >= argc) {
      args.assign(paramQueue_.end() - static_cast<std::ptrdiff_t>(argc),
                  paramQueue_.end());
      paramQueue_.resize(paramQueue_.size() - argc);
    }
    return args;
  };
  const auto resolveArray =
      [&](const std::string &name) -> std::shared_ptr<std::vector<Value>> {
    std::string current = name;
    for (std::size_t step = 0; step <= code.size(); ++step) {
      if (const auto it = arrays_.find(current); it != arrays_.end()) {
        return it->second;
      }
      if (!hasVar(current)) {
        break;
      }
      const Value v = getVar(current);
      const auto *s = std::get_if<std::string>(&v);
      if (!s || *s == current) {
        break;
      }
      current = *s;
    }
    throw std::runtime_error("TACInterpreter: unknown array '" + name + "'");
  };

  std::optional<Value> lastReturn;
  std::size_t ip = 0;
  while (ip < code.size()) {
    const auto &ins = code[ip];

    if (ins.op == "LABEL") {
      ++ip;
      continue;
    }
    if (ins.op == "FUNC_BEGIN") {
      const std::string fnName = parseFuncName(ins.result);
      if (auto it = functions_.find(fnName); it != functions_.end()) {
        ip = it->second.endIp + 1;
        continue;
      }
      ++ip;
      continue;
    }
    if (ins.op == "FUNC_END") {
      if (!callStack_.empty()) {
        const auto frame = std::move(callStack_.back());
        callStack_.pop_back();
        if (!frame.returnTarget.empty()) {
          setValue(frame.returnTarget, int64_t{0});
        }
        ip = frame.returnIp;
        continue;
      }
      ++ip;
      continue;
    }
    if (ins.op == "GOTO") {
      ip = labels_.at(ins.result);
      continue;
    }
    if (ins.op == "IF_FALSE") {
      if (!toBool(resolveValue(ins.arg1))) {
        ip = labels_.at(ins.result);
        continue;
      }
      ++ip;
      continue;
    }
    if (ins.op == "IF_TRUE") {
      if (toBool(resolveValue(ins.arg1))) {
        ip = labels_.at(ins.result);
        continue;
      }
      ++ip;
      continue;
    }
    if (ins.op == "ASSIGN") {
      // Handle array initializer lists: "{10, 20, 30}"
      if (ins.arg1.size() >= 2 && ins.arg1.front() == '{' &&
          ins.arg1.back() == '}') {
        std::vector<Value> elems;
        std::istringstream iss(ins.arg1.substr(1, ins.arg1.size() - 2));
        std::string item;
        while (std::getline(iss, item, ',')) {
          const auto first = item.find_first_not_of(" \t");
          const auto last = item.find_last_not_of(" \t");
          if (first != std::string::npos) {
            elems.push_back(resolveValue(item.substr(first, last - first + 1)));
          }
        }
        arrays_[ins.result] =
            std::make_shared<std::vector<Value>>(std::move(elems));
        setValue(ins.result, ins.result);
      } else {
        const Value v = resolveValue(ins.arg1);
        setValue(ins.result, v);
        if (const auto *s = std::get_if<std::string>(&v)) {
          if (arrays_.contains(*s)) {
            arrays_[ins.result] =
                std::make_shared<std::vector<Value>>(*arrays_.at(*s));
            setValue(ins.result, ins.result);
          }
        }
      }
      ++ip;
      continue;
    }
    if (ins.op == "UNARY") {
      setValue(ins.result, evalUnary(ins.arg1, resolveValue(ins.arg2)));
      ++ip;
      continue;
    }
    if (ins.op == "PARAM") {
      paramQueue_.push_back(resolveValue(ins.arg1));
      ++ip;
      continue;
    }
    if (ins.op == "CALL") {
      const std::size_t argc = static_cast<std::size_t>(std::stoul(ins.arg2));
      std::vector<Value> args = takeArgs(argc);
      std::string funcName = ins.arg1;
      std::string thisObject;
      if (const auto ref = memberRefs_.find(ins.arg1);
          ref != memberRefs_.end()) {
        const auto obj = objects_.find(ref->second.objectId);
        const std::string &member = ref->second.member;
        if (obj == objects_.end() && arrays_.contains(ref->second.objectId)) {
          // Stack initializer lists are stored as array handles; support the
          // same push/pop/top/size operations on them.
          auto arrPtr = arrays_.at(ref->second.objectId);
          if (member == "push") {
            if (args.size() != 1) {
              throw std::runtime_error(
                  "TACInterpreter: stack push expects 1 argument");
            }
            arrPtr->push_back(args[0]);
            setValue(ins.result, int64_t{0});
          } else if (member == "pop" || member == "top") {
            if (!args.empty()) {
              throw std::runtime_error("TACInterpreter: stack " + member +
                                       " expects 0 arguments");
            }
            if (arrPtr->empty()) {
              throw std::runtime_error("TACInterpreter: pop from empty stack");
            }
            const Value top = arrPtr->back();
            if (member == "pop") {
              arrPtr->pop_back();
            }
            setValue(ins.result, top);
          } else if (member == "size") {
            if (!args.empty()) {
              throw std::runtime_error(
                  "TACInterpreter: stack size expects 0 arguments");
            }
            setValue(ins.result,
                     static_cast<int64_t>(arrPtr->size()));
          } else {
            throw std::runtime_error("TACInterpreter: unknown stack method '" +
                                     member + "'");
          }
          ++ip;
          continue;
        }
        if (obj == objects_.end()) {
          throw std::runtime_error("TACInterpreter: unknown object '" +
                                   ref->second.objectId + "'");
        }
        if (obj->second.className == "stack") {
          if (member == "push") {
            if (args.size() != 1) {
              throw std::runtime_error(
                  "TACInterpreter: stack push expects 1 argument");
            }
            obj->second.elements.push_back(args[0]);
            setValue(ins.result, int64_t{0});
          } else if (member == "pop" || member == "top") {
            if (!args.empty()) {
              throw std::runtime_error("TACInterpreter: stack " + member +
                                       " expects 0 arguments");
            }
            if (obj->second.elements.empty()) {
              throw std::runtime_error("TACInterpreter: pop from empty stack");
            }
            const Value top = obj->second.elements.back();
            if (member == "pop") {
              obj->second.elements.pop_back();
            }
            setValue(ins.result, top);
          } else if (member == "size") {
            if (!args.empty()) {
              throw std::runtime_error(
                  "TACInterpreter: stack size expects 0 arguments");
            }
            setValue(ins.result,
                     static_cast<int64_t>(obj->second.elements.size()));
          } else {
            throw std::runtime_error("TACInterpreter: unknown stack method '" +
                                     member + "'");
          }
          ++ip;
          continue;
        }
        thisObject = ref->second.objectId;
        funcName = findMethod(obj->second.className, member);
        if (funcName.empty()) {
          const auto dollar = member.rfind('$');
          if (dollar != std::string::npos) {
            funcName = findOverload(obj->second.className,
                                    member.substr(0, dollar), args);
          }
        }
        if (funcName.empty()) {
          throw std::runtime_error("TACInterpreter: unknown method '" + member +
                                   "' on class '" + obj->second.className +
                                   "'");
        }
      } else if (!callStack_.empty() &&
                 funcName.find(".init") != std::string::npos &&
                 callStack_.back().locals.contains("this")) {
        thisObject = std::get<std::string>(callStack_.back().locals.at("this"));
        if (!functions_.contains(funcName)) {
          const auto dot = funcName.rfind('.');
          funcName = findOverload(funcName.substr(0, dot), "init", args);
        }
      }
      auto it = functions_.find(funcName);
      if (it == functions_.end()) {
        throw std::runtime_error("TACInterpreter: unknown function '" +
                                 ins.arg1 + "'");
      }
      CallFrame frame;
      frame.returnIp = ip + 1;
      frame.returnTarget = ins.result;
      if (!thisObject.empty()) {
        frame.locals["this"] = thisObject;
      }
      for (std::size_t p = 0; p < it->second.params.size() && p < args.size();
           ++p) {
        frame.locals[it->second.params[p]] = args[p];
      }
      callStack_.push_back(std::move(frame));
      ip = it->second.startIp;
      continue;
    }
    if (ins.op == "RETURN") {
      const Value retVal =
          ins.arg1.empty() ? Value{int64_t{0}} : resolveValue(ins.arg1);
      if (!callStack_.empty()) {
        const auto frame = std::move(callStack_.back());
        callStack_.pop_back();
        if (!frame.returnTarget.empty()) {
          setValue(frame.returnTarget, retVal);
        }
        ip = frame.returnIp;
        continue;
      }
      lastReturn = retVal;
      break;
    }
    if (ins.op == "NEW_ARR") {
      const std::size_t sz =
          static_cast<std::size_t>(std::get<int64_t>(resolveValue(ins.arg2)));
      arrays_[ins.result] =
          std::make_shared<std::vector<Value>>(sz, int64_t{0});
      setValue(ins.result, ins.result);
      ++ip;
      continue;
    }
    if (ins.op == "INDEX_LOAD") {
      const auto idx =
          static_cast<std::size_t>(std::get<int64_t>(resolveValue(ins.arg2)));
      setValue(ins.result, resolveArray(ins.arg1)->at(idx));
      ++ip;
      continue;
    }
    if (ins.op == "INDEX_STORE") {
      const auto idx =
          static_cast<std::size_t>(std::get<int64_t>(resolveValue(ins.arg2)));
      resolveArray(ins.arg1)->at(idx) = resolveValue(ins.result);
      ++ip;
      continue;
    }
    if (ins.op == "NEW_OBJ") {
      const std::string objId = "obj_" + std::to_string(nextObjectId_++);
      ObjectInfo obj;
      obj.className = ins.arg1;
      objects_[objId] = std::move(obj);
      setValue(ins.result, objId);

      const std::size_t argc = static_cast<std::size_t>(std::stoul(ins.arg2));
      std::vector<Value> args = takeArgs(argc);
      if (ins.arg1 != "stack") {
        std::string ctor = findOverload(ins.arg1, "init", args);
        if (ctor.empty()) {
          std::string current = ins.arg1;
          for (std::size_t step = 0; step <= classParents_.size(); ++step) {
            const auto parent = classParents_.find(current);
            if (parent == classParents_.end())
              break;
            current = parent->second;
            ctor = findOverload(current, "init", args);
            if (!ctor.empty())
              break;
          }
        }
        if (!ctor.empty()) {
          CallFrame frame;
          frame.returnIp = ip + 1;
          frame.locals["this"] = objId;
          const auto &info = functions_.at(ctor);
          for (std::size_t p = 0; p < info.params.size() && p < args.size();
               ++p) {
            frame.locals[info.params[p]] = args[p];
          }
          callStack_.push_back(std::move(frame));
          ip = info.startIp;
          continue;
        }
      }
      ++ip;
      continue;
    }
    if (ins.op == "MEMBER_LOAD") {
      const std::string objId = std::get<std::string>(resolveValue(ins.arg1));
      if (objects_.contains(objId)) {
        const auto &fields = objects_.at(objId).fields;
        if (const auto field = fields.find(ins.arg2); field != fields.end()) {
          setValue(ins.result, field->second);
        } else {
          // Uninitialized (including inherited) fields default to zero.
          setValue(ins.result, int64_t{0});
        }
      } else if (arrays_.contains(objId)) {
        // Stack/array handles expose push/pop/top/size even though they are
        // not heap objects.
        setValue(ins.result, int64_t{0});
      } else {
        throw std::runtime_error("TACInterpreter: unknown object '" + objId +
                                 "'");
      }
      memberRefs_[ins.result] = {objId, ins.arg2};
      ++ip;
      continue;
    }
    if (ins.op == "MEMBER_STORE") {
      const std::string objId = std::get<std::string>(resolveValue(ins.arg1));
      objects_.at(objId).fields[ins.arg2] = resolveValue(ins.result);
      ++ip;
      continue;
    }

    // Binary operator
    setValue(ins.result, evalBinary(ins.op, resolveValue(ins.arg1),
                                    resolveValue(ins.arg2)));
    ++ip;
  }

  return lastReturn;
}

} // namespace zara::codegen
