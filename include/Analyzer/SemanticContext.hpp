#ifndef SEMANTIC_CONTEXT_HPP
#define SEMANTIC_CONTEXT_HPP

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Analyzer/SemanticTypes.hpp"
#include "Diagnostics.hpp"
#include "SymbolTable.hpp"

namespace zara::semantic {

// Class members (fields and methods) share SymbolInfo: methods set isFunction
// and store their return type in `type` plus parameter types in `paramTypes`.
struct ClassInfo {
  std::string name;
  std::optional<std::string> baseClass;
  std::unordered_map<std::string, SymbolInfo> members;
};

class SemanticContext {
public:
  void reset() {
    symbols_.clearScopes();
    errors_.clear();
    currentReturnType_.reset();
    loopDepth_ = 0;
    inClassMethod_ = false;
    currentClassName_.clear();
    classes_.clear();
    classParents_.clear();
    arraySizes_.clear();
  }

  void pushScope() { symbols_.pushScope(); }

  void popScope() { symbols_.popScope(); }

  [[nodiscard]] SymbolInfo *lookupLocal(const std::string &name) {
    return symbols_.lookupLocal(name);
  }

  [[nodiscard]] SymbolInfo *lookup(const std::string &name) {
    return symbols_.lookup(name);
  }

  [[nodiscard]] bool declare(const SymbolInfo &symbol) {
    return symbols_.declare(symbol);
  }

  [[nodiscard]] SymbolTable &symbolTable() noexcept {
    return symbols_;
  }

  [[nodiscard]] const SymbolTable &symbolTable() const noexcept {
    return symbols_;
  }

  void report(size_t line, size_t column, std::string_view message) {
    errors_.push_back(SemanticError{line, column, std::string(message)});
    zara::diagnostics::printError(line, column, message);
  }

  [[nodiscard]] bool hasErrors() const noexcept {
    return !errors_.empty();
  }

  [[nodiscard]] const std::vector<SemanticError> &errors() const noexcept {
    return errors_;
  }

  [[nodiscard]] std::optional<Type> currentReturnType() const {
    return currentReturnType_;
  }

  void setCurrentReturnType(std::optional<Type> t) {
    currentReturnType_ = std::move(t);
  }

  [[nodiscard]] int loopDepth() const {
    return loopDepth_;
  }

  void enterLoop() {
    ++loopDepth_;
  }

  void leaveLoop() {
    if (loopDepth_ > 0)
      --loopDepth_;
  }

  [[nodiscard]] bool inClassMethod() const {
    return inClassMethod_;
  }

  void setInClassMethod(bool v) {
    inClassMethod_ = v;
  }

  [[nodiscard]] const std::string &currentClassName() const {
    return currentClassName_;
  }

  void setCurrentClassName(std::string name) {
    currentClassName_ = std::move(name);
  }

  void registerClass(ClassInfo info) {
    if (info.baseClass) {
      classParents_[info.name] = *info.baseClass;
    } else {
      classParents_.erase(info.name);
    }
    classes_[info.name] = std::move(info);
  }

  [[nodiscard]] const ClassInfo *findClass(const std::string &name) const {
    const auto it = classes_.find(name);
    return it == classes_.end() ? nullptr : &it->second;
  }

  // Parent links consumed by TACInterpreter for inherited/overridden dispatch.
  [[nodiscard]] const std::unordered_map<std::string, std::string> &
  classHierarchy() const noexcept {
    return classParents_;
  }

  [[nodiscard]] bool isSubclass(const std::string &derived,
                                const std::string &base) const {
    std::string current = derived;
    for (std::size_t steps = 0; steps <= classes_.size(); ++steps) {
      if (current == base) {
        return true;
      }
      const auto it = classParents_.find(current);
      if (it == classParents_.end()) {
        return false;
      }
      current = it->second;
    }
    return false;
  }

  [[nodiscard]] const SymbolInfo *
  resolveField(const std::string &className, const std::string &fieldName) const {
    return resolveMember(className, fieldName, false);
  }

  [[nodiscard]] const SymbolInfo *resolveMethod(const std::string &className,
                                                const std::string &methodName) const {
    return resolveMember(className, methodName, true);
  }

  [[nodiscard]] bool sameType(const Type &a, const Type &b) const {
    if (a.kind != b.kind)
      return false;

    if (a.kind == TypeKind::Class)
      return a.className == b.className;

    if (a.kind == TypeKind::Array || a.kind == TypeKind::Stack)
      return a.elementTypeName == b.elementTypeName;

    return true;
  }

  [[nodiscard]] bool isValidTypeName(const std::string &name,
                                     bool allowVoid = false) const {
    const std::string base = stripArraySuffix(name);
    if (base == "int" || base == "float" || base == "string" ||
        base == "bool" || base == "array" || base == "stack" ||
        (allowVoid && base == "void")) {
      return true;
    }
    return findClass(base) != nullptr;
  }

  [[nodiscard]] static std::string stripArraySuffix(const std::string &name) {
    return name.size() > 2 && name.ends_with("[]")
               ? name.substr(0, name.size() - 2)
               : name;
  }

  void recordArraySize(const std::string &name, std::size_t size) {
    arraySizes_[name] = size;
  }

  [[nodiscard]] std::optional<std::size_t>
  arraySize(const std::string &name) const {
    if (const auto it = arraySizes_.find(name); it != arraySizes_.end()) {
      return it->second;
    }
    return std::nullopt;
  }

  [[nodiscard]] bool isAssignable(const Type &target,
                                  const Type &source) const {
    if (target.isUnknown() || source.isUnknown())
      return true;

    if (sameType(target, source))
      return true;

    // A derived object is assignable to a base class variable.
    if (target.kind == TypeKind::Class && source.kind == TypeKind::Class &&
        isSubclass(source.className, target.className)) {
      return true;
    }

    // Numeric widening: int -> float.
    if (target.kind == TypeKind::Float && source.kind == TypeKind::Int)
      return true;

    // Typed arrays and stacks accept homogeneous initializer lists and
    // covariant element types; arrays and stacks remain distinct types.
    if ((target.kind == TypeKind::Array || target.kind == TypeKind::Stack) &&
        (source.kind == TypeKind::Array || source.kind == TypeKind::Stack)) {
      const bool compatibleKinds =
          target.kind == source.kind || source.isInitializerList;
      if (!compatibleKinds)
        return false;
      if (source.elementTypeName.empty() || target.elementTypeName.empty())
        return true;
      const Type targetElem = typeFromName(target.elementTypeName);
      const Type sourceElem = typeFromName(source.elementTypeName);
      return isAssignable(targetElem, sourceElem);
    }

    return false;
  }

private:
  // Walks the single-inheritance chain; `wantFunction` distinguishes methods
  // from fields sharing the same member name.
  [[nodiscard]] const SymbolInfo *resolveMember(const std::string &className,
                                                const std::string &name,
                                                bool wantFunction) const {
    std::string current = className;
    for (std::size_t steps = 0; steps <= classes_.size(); ++steps) {
      const ClassInfo *info = findClass(current);
      if (!info) {
        return nullptr;
      }
      if (const auto it = info->members.find(name); it != info->members.end()) {
        if (it->second.isFunction == wantFunction) {
          return &it->second;
        }
      }
      if (!info->baseClass) {
        return nullptr;
      }
      current = *info->baseClass;
    }
    return nullptr;
  }

  SymbolTable symbols_;
  std::vector<SemanticError> errors_;
  std::optional<Type> currentReturnType_;
  int loopDepth_{0};
  bool inClassMethod_{false};
  std::string currentClassName_;
  std::unordered_map<std::string, ClassInfo> classes_;
  std::unordered_map<std::string, std::string> classParents_;
  std::unordered_map<std::string, std::size_t> arraySizes_;
};

} // namespace zara::semantic

#endif // SEMANTIC_CONTEXT_HPP