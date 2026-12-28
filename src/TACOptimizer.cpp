#include "Opt/TACOptimizer.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <exception>
#include <functional>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace zara::opt {
namespace {

using zara::sdt::IRInstruction;

// Mirrors zara::codegen::Value so folded literals round-trip through
// TACInterpreter::resolveValue without changing runtime types.
using Value = std::variant<int64_t, double, bool, std::string>;
using NameSet = std::unordered_set<std::string>;

const NameSet kBinaryOps = {"+",  "-",  "*",  "/",  "==", "!=",
                            "<",  "<=", ">",  ">=", "&&", "||"};
const NameSet kBarrierOps = {"LABEL",        "GOTO",         "IF_FALSE",
                             "IF_TRUE",      "FUNC_BEGIN",   "FUNC_END",
                             "RETURN",       "CALL",         "PARAM",
                             "NEW_ARR",      "NEW_OBJ",      "INDEX_LOAD",
                             "INDEX_STORE",  "MEMBER_LOAD",  "MEMBER_STORE"};
const NameSet kNonDefOps = {"LABEL",       "GOTO",        "IF_FALSE",
                            "IF_TRUE",     "FUNC_BEGIN",  "FUNC_END",
                            "INDEX_STORE", "MEMBER_STORE"};

bool isBinaryOp(const std::string &op) { return kBinaryOps.contains(op); }

bool isInitializerList(const std::string &text) {
  return text.size() >= 2 && text.front() == '{' && text.back() == '}';
}

bool isTemp(const std::string &name) {
  if (name.size() < 2 || name.front() != 't') {
    return false;
  }
  for (std::size_t i = 1; i < name.size(); ++i) {
    if (!std::isdigit(static_cast<unsigned char>(name[i]))) {
      return false;
    }
  }
  return true;
}

bool definesValue(const IRInstruction &ins) {
  return !ins.result.empty() && !kNonDefOps.contains(ins.op);
}

std::optional<Value> parseLiteral(const std::string &text) {
  if (text == "true") {
    return true;
  }
  if (text == "false") {
    return false;
  }
  if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
    return text.substr(1, text.size() - 2);
  }
  // The interpreter treats an empty operand as 0; never fold it away because
  // replacing "" with "0" would hide malformed TAC rather than preserve it.
  if (text.empty()) {
    return std::nullopt;
  }
  const char first = text.front();
  if (std::isdigit(static_cast<unsigned char>(first)) ||
      (first == '-' && text.size() > 1 &&
       std::isdigit(static_cast<unsigned char>(text[1])))) {
    try {
      std::size_t pos = 0;
      if (text.find('.') != std::string::npos) {
        const double d = std::stod(text, &pos);
        if (pos == text.size() && std::isfinite(d)) {
          return d;
        }
      } else {
        const long long i = std::stoll(text, &pos);
        if (pos == text.size()) {
          return static_cast<int64_t>(i);
        }
      }
    } catch (const std::exception &) {
      return std::nullopt;
    }
  }
  return std::nullopt;
}

bool isNumericLiteral(const std::string &text) {
  const auto lit = parseLiteral(text);
  return lit.has_value() &&
         (std::holds_alternative<int64_t>(*lit) ||
          std::holds_alternative<double>(*lit));
}

std::optional<std::string> literalToString(const Value &value) {
  if (const auto *i = std::get_if<int64_t>(&value)) {
    return std::to_string(*i);
  }
  if (const auto *b = std::get_if<bool>(&value)) {
    return *b ? "true" : "false";
  }
  if (const auto *s = std::get_if<std::string>(&value)) {
    return "\"" + *s + "\"";
  }
  if (const auto *d = std::get_if<double>(&value)) {
    if (!std::isfinite(*d)) {
      return std::nullopt;
    }
    std::ostringstream oss;
    oss << std::setprecision(std::numeric_limits<double>::max_digits10) << *d;
    std::string text = oss.str();
    // resolveValue only calls std::stod when the text contains '.'.
    if (text.find('.') == std::string::npos) {
      const auto exponent = text.find_first_of("eE");
      if (exponent == std::string::npos) {
        text += ".0";
      } else {
        text.insert(exponent, ".0");
      }
    }
    return text;
  }
  return std::nullopt;
}

bool isFloat(const Value &v) { return std::holds_alternative<double>(v); }

bool toBool(const Value &v) {
  if (const auto *b = std::get_if<bool>(&v)) {
    return *b;
  }
  if (const auto *i = std::get_if<int64_t>(&v)) {
    return *i != 0;
  }
  if (const auto *d = std::get_if<double>(&v)) {
    return *d != 0.0;
  }
  if (const auto *s = std::get_if<std::string>(&v)) {
    return !s->empty();
  }
  return false;
}

std::optional<double> toDouble(const Value &v) {
  if (const auto *d = std::get_if<double>(&v)) {
    return *d;
  }
  if (const auto *i = std::get_if<int64_t>(&v)) {
    return static_cast<double>(*i);
  }
  if (const auto *b = std::get_if<bool>(&v)) {
    return *b ? 1.0 : 0.0;
  }
  return std::nullopt;
}

std::optional<Value> evalUnary(const std::string &op, const Value &val) {
  if (op == "-") {
    if (isFloat(val)) {
      return -std::get<double>(val);
    }
    if (const auto *i = std::get_if<int64_t>(&val)) {
      if (*i == std::numeric_limits<int64_t>::min()) {
        return std::nullopt; // overflow
      }
      return -*i;
    }
    return std::nullopt;
  }
  if (op == "+") {
    return std::holds_alternative<int64_t>(val) ||
                   std::holds_alternative<double>(val)
               ? std::optional<Value>{val}
               : std::nullopt;
  }
  if (op == "!") {
    return !toBool(val);
  }
  return std::nullopt;
}

std::optional<Value> evalBinary(const std::string &op, const Value &lhs,
                                const Value &rhs) {
  if (op == "&&") {
    return toBool(lhs) && toBool(rhs);
  }
  if (op == "||") {
    return toBool(lhs) || toBool(rhs);
  }
  if (op == "==" || op == "!=") {
    bool equal = false;
    if (std::holds_alternative<std::string>(lhs) &&
        std::holds_alternative<std::string>(rhs)) {
      equal = std::get<std::string>(lhs) == std::get<std::string>(rhs);
    } else if (std::holds_alternative<bool>(lhs) &&
               std::holds_alternative<bool>(rhs)) {
      equal = std::get<bool>(lhs) == std::get<bool>(rhs);
    } else {
      const auto a = toDouble(lhs);
      const auto b = toDouble(rhs);
      if (!a || !b) {
        return std::nullopt;
      }
      equal = *a == *b;
    }
    return op == "==" ? equal : !equal;
  }
  if (op == "<" || op == "<=" || op == ">" || op == ">=") {
    const auto a = toDouble(lhs);
    const auto b = toDouble(rhs);
    if (!a || !b) {
      return std::nullopt;
    }
    if (op == "<") {
      return *a < *b;
    }
    if (op == "<=") {
      return *a <= *b;
    }
    if (op == ">") {
      return *a > *b;
    }
    return *a >= *b;
  }

  const bool useFloat = isFloat(lhs) || isFloat(rhs);
  if (op == "+") {
    if (useFloat) {
      const auto a = toDouble(lhs);
      const auto b = toDouble(rhs);
      return a && b ? std::optional<Value>{*a + *b} : std::nullopt;
    }
    if (!std::holds_alternative<int64_t>(lhs) ||
        !std::holds_alternative<int64_t>(rhs)) {
      return std::nullopt;
    }
    const int64_t a = std::get<int64_t>(lhs);
    const int64_t b = std::get<int64_t>(rhs);
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
    if ((b > 0 && a > kMax - b) || (b < 0 && a < kMin - b)) {
      return std::nullopt;
    }
    return a + b;
  }
  if (op == "-") {
    if (useFloat) {
      const auto a = toDouble(lhs);
      const auto b = toDouble(rhs);
      return a && b ? std::optional<Value>{*a - *b} : std::nullopt;
    }
    if (!std::holds_alternative<int64_t>(lhs) ||
        !std::holds_alternative<int64_t>(rhs)) {
      return std::nullopt;
    }
    const int64_t a = std::get<int64_t>(lhs);
    const int64_t b = std::get<int64_t>(rhs);
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
    if ((b < 0 && a > kMax + b) || (b > 0 && a < kMin + b)) {
      return std::nullopt;
    }
    return a - b;
  }
  if (op == "*") {
    if (useFloat) {
      const auto a = toDouble(lhs);
      const auto b = toDouble(rhs);
      return a && b ? std::optional<Value>{*a * *b} : std::nullopt;
    }
    if (!std::holds_alternative<int64_t>(lhs) ||
        !std::holds_alternative<int64_t>(rhs)) {
      return std::nullopt;
    }
    const int64_t a = std::get<int64_t>(lhs);
    const int64_t b = std::get<int64_t>(rhs);
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
    if (a == 0 || b == 0) {
      return int64_t{0};
    }
    if ((a == -1 && b == kMin) || (b == -1 && a == kMin)) {
      return std::nullopt;
    }
    if (a > 0) {
      if (b > 0 ? a > kMax / b : b < kMin / a) {
        return std::nullopt;
      }
    } else {
      if (b > 0 ? a < kMin / b : a < kMax / b) {
        return std::nullopt;
      }
    }
    return a * b;
  }
  if (op == "/") {
    const auto denom = toDouble(rhs);
    if (!denom || *denom == 0.0) {
      return std::nullopt; // Preserve division-by-zero runtime errors.
    }
    if (useFloat) {
      const auto a = toDouble(lhs);
      return a ? std::optional<Value>{*a / *denom} : std::nullopt;
    }
    if (!std::holds_alternative<int64_t>(lhs) ||
        !std::holds_alternative<int64_t>(rhs)) {
      return std::nullopt;
    }
    const int64_t a = std::get<int64_t>(lhs);
    const int64_t b = std::get<int64_t>(rhs);
    if (a == std::numeric_limits<int64_t>::min() && b == -1) {
      return std::nullopt;
    }
    return a / b;
  }
  return std::nullopt;
}

void addUse(NameSet &uses, const std::string &name) {
  if (name.empty() || isInitializerList(name) || parseLiteral(name).has_value()) {
    return;
  }
  uses.insert(name);
}

// Variable names read by an instruction (literals and jump labels excluded).
NameSet usesOf(const IRInstruction &ins) {
  NameSet uses;
  const auto add = [&](const std::string &name) { addUse(uses, name); };
  if (ins.op == "LABEL" || ins.op == "GOTO" || ins.op == "FUNC_BEGIN" ||
      ins.op == "FUNC_END" || ins.op == "NEW_OBJ") {
    return uses;
  }
  if (ins.op == "UNARY") {
    add(ins.arg2); // arg1 holds the unary operator string.
  } else if (ins.op == "MEMBER_LOAD") {
    add(ins.arg1); // arg2 is a field name, not a variable.
  } else if (ins.op == "MEMBER_STORE") {
    add(ins.arg1);
    add(ins.result); // Stores use `result` as the value operand.
  } else if (ins.op == "INDEX_STORE") {
    add(ins.arg1);
    add(ins.arg2);
    add(ins.result);
  } else if (ins.op == "INDEX_LOAD") {
    add(ins.arg1);
    add(ins.arg2);
  } else if (ins.op == "NEW_ARR") {
    add(ins.arg2);
  } else if (ins.op == "CALL") {
    add(ins.arg1);
  } else if (ins.op == "IF_FALSE" || ins.op == "IF_TRUE" ||
             ins.op == "RETURN" || ins.op == "PARAM") {
    add(ins.arg1);
  } else if (ins.op == "ASSIGN") {
    if (isInitializerList(ins.arg1)) {
      // Initializer lists may embed temporary operands: "{t0, t1}".
      const std::string inner = ins.arg1.substr(1, ins.arg1.size() - 2);
      std::size_t start = 0;
      while (start <= inner.size()) {
        const auto comma = inner.find(',', start);
        const auto item = inner.substr(start, comma == std::string::npos
                                                  ? std::string::npos
                                                  : comma - start);
        const auto first = item.find_first_not_of(" \t");
        const auto last = item.find_last_not_of(" \t");
        if (first != std::string::npos) {
          add(item.substr(first, last - first + 1));
        }
        if (comma == std::string::npos) {
          break;
        }
        start = comma + 1;
      }
    } else {
      add(ins.arg1);
    }
  } else {
    // Binary operator.
    add(ins.arg1);
    add(ins.arg2);
  }
  return uses;
}

bool sameCode(const std::vector<IRInstruction> &a,
              const std::vector<IRInstruction> &b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (a[i].op != b[i].op || a[i].arg1 != b[i].arg1 ||
        a[i].arg2 != b[i].arg2 || a[i].result != b[i].result) {
      return false;
    }
  }
  return true;
}

struct CFG {
  std::vector<std::vector<int>> succ;
  std::vector<std::vector<int>> pred;
  std::vector<uint8_t> reachable;
  // dom[node][d] == 1 iff instruction d dominates node (instruction-granular).
  std::vector<std::vector<uint8_t>> dom;
};

CFG buildCFG(const std::vector<IRInstruction> &code) {
  const int n = static_cast<int>(code.size());
  const int entry = n;
  std::unordered_map<std::string, int> labelIndex;
  std::unordered_map<int, int> funcEndAfter;
  for (int i = 0; i < n; ++i) {
    if (code[i].op == "LABEL") {
      labelIndex[code[i].result] = i;
    } else if (code[i].op == "FUNC_BEGIN") {
      int end = i + 1;
      while (end < n && code[end].op != "FUNC_END") {
        ++end;
      }
      funcEndAfter[i] = end;
    }
  }

  auto normalSucc = [&](int i) -> std::vector<int> {
    const auto &ins = code[i];
    if (ins.op == "FUNC_END" || ins.op == "RETURN") {
      return {};
    }
    if (ins.op == "GOTO") {
      if (auto it = labelIndex.find(ins.result); it != labelIndex.end()) {
        return {it->second};
      }
      return {};
    }
    if (ins.op == "IF_FALSE" || ins.op == "IF_TRUE") {
      std::vector<int> out;
      if (auto it = labelIndex.find(ins.result); it != labelIndex.end()) {
        out.push_back(it->second);
      }
      if (i + 1 < n) {
        out.push_back(i + 1);
      }
      return out;
    }
    return i + 1 < n ? std::vector<int>{i + 1} : std::vector<int>{};
  };

  auto topSucc = [&](int i) -> std::vector<int> {
    if (code[i].op == "FUNC_BEGIN") {
      const int next = funcEndAfter.at(i) + 1;
      return next < n ? std::vector<int>{next} : std::vector<int>{};
    }
    return normalSucc(i);
  };

  auto bfs = [&](std::vector<int> starts, const auto &transition) {
    std::vector<uint8_t> seen(n, 0);
    std::vector<int> stack;
    for (int s : starts) {
      if (s >= 0 && s < n && !seen[s]) {
        seen[s] = 1;
        stack.push_back(s);
      }
    }
    while (!stack.empty()) {
      const int cur = stack.back();
      stack.pop_back();
      for (int next : transition(cur)) {
        if (next >= 0 && next < n && !seen[next]) {
          seen[next] = 1;
          stack.push_back(next);
        }
      }
    }
    return seen;
  };

  // Top-level flow skips function bodies; body entries are callable roots.
  const auto topReachable = bfs(n > 0 ? std::vector<int>{0} : std::vector<int>{},
                                topSucc);
  std::vector<int> bodyStarts;
  for (const auto &[begin, end] : funcEndAfter) {
    if (begin + 1 < n) {
      bodyStarts.push_back(begin + 1);
    }
  }
  const auto bodyReachable = bfs(bodyStarts, normalSucc);

  CFG cfg;
  cfg.succ.assign(n + 1, {});
  cfg.pred.assign(n + 1, {});
  cfg.reachable.assign(n + 1, 0);
  cfg.reachable[entry] = 1;
  for (int i = 0; i < n; ++i) {
    cfg.reachable[i] = topReachable[i] || bodyReachable[i];
  }

  if (n > 0 && cfg.reachable[0]) {
    cfg.pred[0].push_back(entry);
    cfg.succ[entry].push_back(0);
  }
  for (int i = 0; i < n; ++i) {
    if (!cfg.reachable[i]) {
      continue;
    }
    for (int next : (topReachable[i] ? topSucc(i) : normalSucc(i))) {
      if (cfg.reachable[next]) {
        cfg.succ[i].push_back(next);
        cfg.pred[next].push_back(i);
      }
    }
    if (code[i].op == "FUNC_BEGIN" && i + 1 < n) {
      cfg.pred[i + 1].push_back(entry);
      cfg.succ[entry].push_back(i + 1);
    }
  }

  // Iterative dominator intersection (nodes 0..n-1 plus synthetic entry).
  cfg.dom.assign(n + 1, std::vector<uint8_t>(n + 1, 1));
  std::fill(cfg.dom[entry].begin(), cfg.dom[entry].end(), 0);
  cfg.dom[entry][entry] = 1;
  bool changed = true;
  while (changed) {
    changed = false;
    for (int i = 0; i < n; ++i) {
      if (!cfg.reachable[i]) {
        continue;
      }
      std::vector<uint8_t> nextDom(n + 1, 0);
      bool first = true;
      for (int p : cfg.pred[i]) {
        if (!cfg.reachable[p]) {
          continue;
        }
        if (first) {
          nextDom = cfg.dom[p];
          first = false;
        } else {
          for (int d = 0; d <= n; ++d) {
            nextDom[d] = nextDom[d] && cfg.dom[p][d];
          }
        }
      }
      nextDom[i] = 1;
      if (nextDom != cfg.dom[i]) {
        cfg.dom[i] = std::move(nextDom);
        changed = true;
      }
    }
  }
  return cfg;
}

std::vector<IRInstruction>
removeUnreachable(const std::vector<IRInstruction> &code,
                  OptimizationStats &stats) {
  const CFG cfg = buildCFG(code);
  std::vector<IRInstruction> kept;
  for (std::size_t i = 0; i < code.size(); ++i) {
    const auto &ins = code[i];
    if (cfg.reachable[static_cast<int>(i)] || ins.op == "FUNC_BEGIN" ||
        ins.op == "FUNC_END") {
      kept.push_back(ins);
    }
  }

  // Never drop a label that is still the target of a jump.
  NameSet targets;
  for (const auto &ins : kept) {
    if (ins.op == "GOTO" || ins.op == "IF_FALSE" || ins.op == "IF_TRUE") {
      targets.insert(ins.result);
    }
  }
  std::vector<IRInstruction> out;
  for (const auto &ins : kept) {
    if (ins.op == "LABEL" && !targets.contains(ins.result)) {
      continue;
    }
    out.push_back(ins);
  }
  stats.eliminated += code.size() - out.size();
  return out;
}

// Unique definition index per value (ambiguous definitions map to -1).
// Unique definition index per value (ambiguous definitions map to -1).
struct DefMap {
  std::unordered_map<std::string, int> index;
};

DefMap buildDefMap(const std::vector<IRInstruction> &code) {
  DefMap map;
  std::unordered_map<std::string, int> count;
  for (int i = 0; i < static_cast<int>(code.size()); ++i) {
    if (definesValue(code[i])) {
      const auto &name = code[i].result;
      ++count[name];
      map.index[name] = count[name] == 1 ? i : -1;
    }
  }
  return map;
}

// An operand is provably numeric only when built from numeric literals and
// numeric arithmetic through unique definitions. Both algebraic identities and
// LICM rely on this to avoid changing runtime behavior (e.g. throwing on
// string arithmetic in a zero-iteration loop).
class NumericCheck {
public:
  NumericCheck(const std::vector<IRInstruction> &code, const DefMap &defs)
      : code_(code), defs_(defs) {}

  bool operator()(const std::string &name, NameSet &visiting) {
    if (isNumericLiteral(name) || knownNumeric_.contains(name)) {
      return true;
    }
    if (!visiting.insert(name).second) {
      return false; // Cycle: value depends on itself.
    }
    const auto it = defs_.index.find(name);
    bool numeric = false;
    if (it != defs_.index.end() && it->second >= 0) {
      const IRInstruction &def = code_[it->second];
      if (def.op == "ASSIGN") {
        numeric = (*this)(def.arg1, visiting);
      } else if (def.op == "UNARY" && (def.arg1 == "-" || def.arg1 == "+")) {
        numeric = (*this)(def.arg2, visiting);
      } else if (isBinaryOp(def.op) && (def.op == "+" || def.op == "-" ||
                                        def.op == "*" || def.op == "/")) {
        numeric = (*this)(def.arg1, visiting) && (*this)(def.arg2, visiting);
      }
    }
    visiting.erase(name);
    // Only cache positive results; a negative result may depend on the current
    // cycle-detection set rather than the definition alone.
    if (numeric) {
      knownNumeric_.insert(name);
    }
    return numeric;
  }

private:
  const std::vector<IRInstruction> &code_;
  const DefMap &defs_;
  NameSet knownNumeric_;
};

std::vector<IRInstruction>
foldConstants(const std::vector<IRInstruction> &code,
              OptimizationStats &stats) {
  const CFG cfg = buildCFG(code);
  const DefMap defs = buildDefMap(code);
  NumericCheck isProvablyNumeric(code, defs);
  std::unordered_map<std::string, Value> constants;

  auto operandValue = [&](const std::string &name) -> std::optional<Value> {
    if (const auto lit = parseLiteral(name)) {
      return lit;
    }
    if (const auto it = constants.find(name); it != constants.end()) {
      return it->second;
    }
    return std::nullopt;
  };

  // Safe algebraic identities for provably numeric operands. They preserve the
  // operand's exact runtime type (int64 vs double).
  const auto isIntLiteral = [](const std::string &text, int64_t expected) {
    const auto lit = parseLiteral(text);
    return lit.has_value() && std::holds_alternative<int64_t>(*lit) &&
           std::get<int64_t>(*lit) == expected;
  };
  auto identityCopy = [&](const IRInstruction &ins, int index) -> std::string {
    if (!isBinaryOp(ins.op)) {
      return {};
    }
    // Only integer 0/1 preserve the operand's exact runtime type; 0.0 or 1.0
    // would promote an int64 operand to double in the interpreter.
    const auto &a = ins.arg1;
    const auto &b = ins.arg2;
    const bool aZero = isIntLiteral(a, 0);
    const bool bZero = isIntLiteral(b, 0);
    const bool aOne = isIntLiteral(a, 1);
    const bool bOne = isIntLiteral(b, 1);
    if ((ins.op == "+" && (aZero || bZero)) ||
        (ins.op == "-" && bZero) ||
        (ins.op == "*" && (aOne || bOne)) ||
        (ins.op == "/" && bOne)) {
      const std::string other = (aZero || aOne) ? b : a;
      if (other.empty() || isInitializerList(other)) {
        return {};
      }
      // The operand's unique numeric definition must dominate this use.
      const auto it = defs.index.find(other);
      NameSet visiting;
      if (it == defs.index.end() || it->second < 0 ||
          !cfg.dom[index][it->second] || !isProvablyNumeric(other, visiting)) {
        return {};
      }
      return other;
    }
    return {};
  };

  std::vector<IRInstruction> out;
  out.reserve(code.size());
  for (int i = 0; i < static_cast<int>(code.size()); ++i) {
    IRInstruction ins = code[i];
    if (kBarrierOps.contains(ins.op)) {
      constants.clear();
    } else if (ins.op == "UNARY" ||
               (isBinaryOp(ins.op) && !ins.result.empty())) {
      std::optional<Value> folded;
      if (ins.op == "UNARY") {
        if (const auto rhs = operandValue(ins.arg2)) {
          folded = evalUnary(ins.arg1, *rhs);
        }
      } else {
        const auto lhs = operandValue(ins.arg1);
        const auto rhs = operandValue(ins.arg2);
        if (lhs && rhs) {
          folded = evalBinary(ins.op, *lhs, *rhs);
        } else if (const std::string copy = identityCopy(ins, i);
                   !copy.empty()) {
          ins = {"ASSIGN", copy, "", ins.result};
          ++stats.folded;
        }
      }
      if (folded) {
        if (const auto literal = literalToString(*folded)) {
          ins = {"ASSIGN", *literal, "", ins.result};
          ++stats.folded;
        }
      }
    }

    if (definesValue(ins)) {
      constants.erase(ins.result);
      if (ins.op == "ASSIGN") {
        if (const auto lit = parseLiteral(ins.arg1)) {
          constants[ins.result] = *lit;
        }
      }
    }
    out.push_back(std::move(ins));
  }
  return out;
}

std::vector<IRInstruction>
eliminateDead(const std::vector<IRInstruction> &code,
              OptimizationStats &stats) {
  const CFG cfg = buildCFG(code);
  const int n = static_cast<int>(code.size());

  // A call may read or write any non-temp global, so treat all such names as
  // used at every call site.
  NameSet globalNames;
  std::vector<NameSet> uses(n), defs(n);
  for (int i = 0; i < n; ++i) {
    uses[i] = usesOf(code[i]);
    if (definesValue(code[i])) {
      defs[i].insert(code[i].result);
      if (!isTemp(code[i].result)) {
        globalNames.insert(code[i].result);
      }
    }
    for (const auto &name : uses[i]) {
      if (!isTemp(name)) {
        globalNames.insert(name);
      }
    }
  }
  for (int i = 0; i < n; ++i) {
    if (code[i].op == "CALL") {
      uses[i].insert(globalNames.begin(), globalNames.end());
    }
  }

  std::vector<NameSet> liveIn(n), liveOut(n);
  bool changed = true;
  while (changed) {
    changed = false;
    for (int i = n - 1; i >= 0; --i) {
      NameSet out;
      for (int s : cfg.succ[i]) {
        if (s < n) {
          out.insert(liveIn[s].begin(), liveIn[s].end());
        }
      }
      NameSet in = uses[i];
      for (const auto &name : out) {
        if (!defs[i].contains(name)) {
          in.insert(name);
        }
      }
      if (out != liveOut[i] || in != liveIn[i]) {
        liveOut[i] = std::move(out);
        liveIn[i] = std::move(in);
        changed = true;
      }
    }
  }

  // Non-temp variables whose value comes from an observable operation (a call,
  // array/member read, allocation) are part of the VM's final state even when
  // no TAC instruction reads them afterwards.
  NameSet stateDerived;
  for (int i = 0; i < n; ++i) {
    const auto &ins = code[i];
    if (!definesValue(ins)) {
      continue;
    }
    const bool readsState =
        ins.op == "CALL" || ins.op == "INDEX_LOAD" || ins.op == "MEMBER_LOAD" ||
        ins.op == "NEW_OBJ" || ins.op == "NEW_ARR" ||
        isInitializerList(ins.arg1);
    if (readsState) {
      stateDerived.insert(ins.result);
    }
  }
  bool propagated = true;
  while (propagated) {
    propagated = false;
    for (int i = 0; i < n; ++i) {
      const auto &ins = code[i];
      if (!definesValue(ins) || stateDerived.contains(ins.result)) {
        continue;
      }
      for (const auto &name : uses[i]) {
        if (stateDerived.contains(name)) {
          stateDerived.insert(ins.result);
          propagated = true;
          break;
        }
      }
    }
  }

  std::vector<IRInstruction> out;
  out.reserve(code.size());
  for (int i = 0; i < n; ++i) {
    const auto &ins = code[i];
    const bool pureAssignment =
        ins.op == "ASSIGN" && !isInitializerList(ins.arg1);
    // Never delete a division: even a dead one may throw on division by zero.
    const bool removablePure = pureAssignment || ins.op == "UNARY" ||
                               (isBinaryOp(ins.op) && ins.op != "/");
    const bool observableGlobal =
        !isTemp(ins.result) && stateDerived.contains(ins.result);
    if (removablePure && definesValue(ins) &&
        !liveOut[i].contains(ins.result) && !observableGlobal) {
      ++stats.eliminated;
      continue;
    }
    out.push_back(ins);
  }
  return out;
}

std::vector<IRInstruction>
hoistLoopInvariants(const std::vector<IRInstruction> &code,
                    OptimizationStats &stats) {
  const CFG cfg = buildCFG(code);
  const int n = static_cast<int>(code.size());

  const DefMap defs = buildDefMap(code);
  NumericCheck isProvablyNumeric(code, defs);
  std::unordered_map<std::string, std::vector<int>> useSites;
  for (int i = 0; i < n; ++i) {
    for (const auto &name : usesOf(code[i])) {
      useSites[name].push_back(i);
    }
  }

  struct Loop {
    int header;
    std::vector<uint8_t> inLoop;
    bool hasCall;
  };
  std::vector<Loop> loops;
  for (int i = 0; i < n; ++i) {
    for (int h : cfg.succ[i]) {
      if (code[h].op != "LABEL" || !cfg.dom[i][h]) {
        continue; // Not a back-edge to a dominating loop header.
      }
      std::vector<uint8_t> inLoop(n, 0);
      inLoop[h] = 1;
      std::vector<int> stack{i};
      while (!stack.empty()) {
        const int b = stack.back();
        stack.pop_back();
        if (b == h || inLoop[b]) {
          continue;
        }
        inLoop[b] = 1;
        for (int p : cfg.pred[b]) {
          if (cfg.reachable[p]) {
            stack.push_back(p);
          }
        }
      }
      bool hasCall = false;
      for (int k = 0; k < n; ++k) {
        if (inLoop[k] && code[k].op == "CALL") {
          hasCall = true;
          break;
        }
      }
      loops.push_back({h, std::move(inLoop), hasCall});
    }
  }

  // Innermost loops first; the fixed-point driver in optimize() handles chains.
  std::stable_sort(loops.begin(), loops.end(), [](const Loop &a, const Loop &b) {
    return a.inLoop.size() < b.inLoop.size();
  });

  struct Hoisted {
    int sourceIndex;
    int header;
  };
  std::vector<uint8_t> removed(n, 0);
  std::vector<Hoisted> hoisted;
  for (const auto &loop : loops) {
    const int h = loop.header;
    // Hoisting immediately before the header is only safe if every entry into
    // the header from outside the loop flows through that position.
    std::vector<int> outsidePreds;
    for (int p : cfg.pred[h]) {
      if (cfg.reachable[p] && !loop.inLoop[p]) {
        outsidePreds.push_back(p);
      }
    }
    if (outsidePreds.size() != 1 || outsidePreds.front() != h - 1 ||
        removed[h]) {
      continue;
    }

    for (int k = 0; k < n; ++k) {
      if (removed[k] || k == h || !loop.inLoop[k]) {
        continue;
      }
      const IRInstruction &ins = code[k];
      if (ins.op != "UNARY" && !isBinaryOp(ins.op)) {
        continue;
      }
      const auto resultDef = defs.index.find(ins.result);
      if (ins.result.empty() || !isTemp(ins.result) ||
          resultDef == defs.index.end() || resultDef->second < 0) {
        continue;
      }
      // All reads of the result must remain dominated by the hoist point.
      bool resultUsesDominated = true;
      if (const auto sites = useSites.find(ins.result);
          sites != useSites.end()) {
        for (int u : sites->second) {
          if (cfg.reachable[u] && !cfg.dom[u][h]) {
            resultUsesDominated = false;
            break;
          }
        }
      }
      if (!resultUsesDominated) {
        continue;
      }

      // Division is hoistable only with a nonzero literal divisor.
      if (ins.op == "/") {
        const auto divisor = parseLiteral(ins.arg2);
        const bool numericDivisor =
            divisor && (std::holds_alternative<int64_t>(*divisor) ||
                        std::holds_alternative<double>(*divisor));
        const auto denom = numericDivisor ? toDouble(*divisor) : std::nullopt;
        if (!denom || *denom == 0.0) {
          continue;
        }
      }

      std::vector<std::string> operands =
          ins.op == "UNARY" ? std::vector<std::string>{ins.arg2}
                            : std::vector<std::string>{ins.arg1, ins.arg2};
      bool invariant = true;
      NameSet visiting;
      for (const auto &name : operands) {
        if (isNumericLiteral(name)) {
          continue;
        }
        const auto def = defs.index.find(name);
        if (def == defs.index.end() || def->second < 0) {
          invariant = false;
          break;
        }
        const int d = def->second;
        if (loop.inLoop[d] || !cfg.dom[h][d] ||
            !isProvablyNumeric(name, visiting)) {
          invariant = false;
          break;
        }
        // A loop containing calls could mutate globals through the callee.
        if (loop.hasCall && !isTemp(name)) {
          invariant = false;
          break;
        }
      }
      if (invariant) {
        removed[k] = 1;
        hoisted.push_back({k, h});
      }
    }
  }

  if (hoisted.empty()) {
    return code;
  }
  stats.hoisted += hoisted.size();
  std::sort(hoisted.begin(), hoisted.end(),
            [](const Hoisted &a, const Hoisted &b) {
              return a.sourceIndex < b.sourceIndex;
            });
  std::unordered_map<int, std::vector<IRInstruction>> beforeHeader;
  for (const auto &item : hoisted) {
    beforeHeader[item.header].push_back(code[item.sourceIndex]);
  }
  std::vector<IRInstruction> out;
  out.reserve(code.size());
  for (int i = 0; i < n; ++i) {
    if (const auto it = beforeHeader.find(i); it != beforeHeader.end()) {
      // Original order preserves dependencies among hoisted instructions.
      for (const auto &ins : it->second) {
        out.push_back(ins);
      }
    }
    if (!removed[i]) {
      out.push_back(code[i]);
    }
  }
  return out;
}

} // namespace

std::vector<IRInstruction>
TACOptimizer::optimize(const std::vector<IRInstruction> &code) {
  OptimizationStats stats;
  return optimize(code, stats);
}

std::vector<IRInstruction>
TACOptimizer::optimize(const std::vector<IRInstruction> &code,
                       OptimizationStats &stats) {
  stats = OptimizationStats{};
  stats.instructionsBefore = code.size();

  std::vector<IRInstruction> current = code;
  constexpr int kMaxRounds = 16;
  for (int round = 0; round < kMaxRounds; ++round) {
    std::vector<IRInstruction> next = removeUnreachable(current, stats);
    next = foldConstants(next, stats);
    next = eliminateDead(next, stats);
    const std::size_t beforeHoist = stats.hoisted;
    next = hoistLoopInvariants(next, stats);
    const bool hoistedThisRound = stats.hoisted != beforeHoist;
    if (sameCode(next, current) && !hoistedThisRound) {
      current = std::move(next);
      break;
    }
    current = std::move(next);
  }

  // Final cleanup removes temporaries that became dead after hoisting/folding.
  current = removeUnreachable(current, stats);
  current = eliminateDead(current, stats);
  stats.instructionsAfter = current.size();
  return current;
}

} // namespace zara::opt
