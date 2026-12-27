#ifndef SEMANTIC_TYPES_HPP
#define SEMANTIC_TYPES_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace zara::semantic {

enum class TypeKind {
  Int,
  Float,
  String,
  Array,
  Stack,
  Bool,
  Void,
  Class,
  Unknown,
};

struct Type {
  TypeKind kind{TypeKind::Unknown};
  std::string className;       // for class/object types
  std::string elementTypeName; // for typed arrays/stacks
  bool isInitializerList{false};

  [[nodiscard]] static Type Int() { return {TypeKind::Int, {}, {}, false}; }
  [[nodiscard]] static Type Float() { return {TypeKind::Float, {}, {}, false}; }
  [[nodiscard]] static Type String() { return {TypeKind::String, {}, {}, false}; }
  [[nodiscard]] static Type Array(std::string elementTypeName = "",
                                  bool isList = false) {
    return {TypeKind::Array, {}, std::move(elementTypeName), isList};
  }
  [[nodiscard]] static Type Stack(std::string elementTypeName = "") {
    return {TypeKind::Stack, {}, std::move(elementTypeName), false};
  }
  [[nodiscard]] static Type Bool() { return {TypeKind::Bool, {}, {}, false}; }
  [[nodiscard]] static Type Void() { return {TypeKind::Void, {}, {}, false}; }
  [[nodiscard]] static Type Unknown() {
    return {TypeKind::Unknown, {}, {}, false};
  }
  [[nodiscard]] static Type Class(std::string name) {
    return {TypeKind::Class, std::move(name), {}, false};
  }

  [[nodiscard]] bool isNumeric() const {
    return kind == TypeKind::Int || kind == TypeKind::Float;
  }
  [[nodiscard]] bool isUnknown() const { return kind == TypeKind::Unknown; }
};

[[nodiscard]] std::string typeToString(const Type &type);
[[nodiscard]] Type typeFromName(std::string_view name);

struct SymbolInfo {
  std::string name;
  Type type;
  bool isFunction{false};
  bool isClass{false};
  std::vector<Type> paramTypes;
  size_t line{1};
  size_t column{1};
};

struct SemanticError {
  size_t line{1};
  size_t column{1};
  std::string message;
};

} // namespace zara::semantic

#endif // SEMANTIC_TYPES_HPP
