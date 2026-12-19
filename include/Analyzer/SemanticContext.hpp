#ifndef SEMANTIC_CONTEXT_HPP
#define SEMANTIC_CONTEXT_HPP

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Analyzer/SemanticTypes.hpp"
#include "Diagnostics.hpp"

namespace zara::semantic {

class SemanticContext {
public:
  void reset() {
    scopes_.clear();
    errors_.clear();
    currentReturnType_.reset();
    loopDepth_ = 0;
    inClassMethod_ = false;
    currentClassName_.clear();
  }

  void pushScope() { scopes_.emplace_back(); }
  void popScope() {
    if (!scopes_.empty())
      scopes_.pop_back();
  }

  [[nodiscard]] SymbolInfo *lookupLocal(const std::string &name) {
    if (scopes_.empty())
      return nullptr;
    auto &scope = scopes_.back().symbols;
    auto it = scope.find(name);
    if (it == scope.end())
      return nullptr;
    return &it->second;
  }

  [[nodiscard]] SymbolInfo *lookup(const std::string &name) {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
      auto found = it->symbols.find(name);
      if (found != it->symbols.end())
        return &found->second;
    }
    return nullptr;
  }

  [[nodiscard]] bool declare(const SymbolInfo &symbol) {
    if (scopes_.empty())
      pushScope();
    auto &scope = scopes_.back().symbols;
    if (scope.contains(symbol.name)) {
      return false;
    }
    scope.emplace(symbol.name, symbol);
    return true;
  }

  void report(size_t line, size_t column, std::string_view message) {
    errors_.push_back(SemanticError{line, column, std::string(message)});
    zara::diagnostics::printError(line, column, message);
  }

  [[nodiscard]] bool hasErrors() const noexcept { return !errors_.empty(); }
  [[nodiscard]] const std::vector<SemanticError> &errors() const noexcept {
    return errors_;
  }

  [[nodiscard]] std::optional<Type> currentReturnType() const {
    return currentReturnType_;
  }
  void setCurrentReturnType(std::optional<Type> t) {
    currentReturnType_ = std::move(t);
  }

  [[nodiscard]] int loopDepth() const { return loopDepth_; }
  void enterLoop() { ++loopDepth_; }
  void leaveLoop() { --loopDepth_; }

  [[nodiscard]] bool inClassMethod() const { return inClassMethod_; }
  void setInClassMethod(bool v) { inClassMethod_ = v; }

  [[nodiscard]] const std::string &currentClassName() const {
    return currentClassName_;
  }
  void setCurrentClassName(std::string name) {
    currentClassName_ = std::move(name);
  }

  [[nodiscard]] bool sameType(const Type &a, const Type &b) const {
    if (a.kind != b.kind)
      return false;
    if (a.kind == TypeKind::Class)
      return a.className == b.className;
    return true;
  }

  [[nodiscard]] bool isAssignable(const Type &target,
                                  const Type &source) const {
    if (target.isUnknown() || source.isUnknown())
      return true;
    if (sameType(target, source))
      return true;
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

private:
  struct Scope {
    std::unordered_map<std::string, SymbolInfo> symbols;
  };

  std::vector<Scope> scopes_;
  std::vector<SemanticError> errors_;
  std::optional<Type> currentReturnType_;
  int loopDepth_{0};
  bool inClassMethod_{false};
  std::string currentClassName_;
};

} // namespace zara::semantic

#endif // SEMANTIC_CONTEXT_HPP
