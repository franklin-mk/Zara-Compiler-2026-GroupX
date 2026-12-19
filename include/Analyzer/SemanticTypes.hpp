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
  std::string className; // for class/object types

  [[nodiscard]] static Type Int() { return {TypeKind::Int, {}}; }
  [[nodiscard]] static Type Float() { return {TypeKind::Float, {}}; }
  [[nodiscard]] static Type String() { return {TypeKind::String, {}}; }
  [[nodiscard]] static Type Array() { return {TypeKind::Array, {}}; }
  [[nodiscard]] static Type Stack() { return {TypeKind::Stack, {}}; }
  [[nodiscard]] static Type Bool() { return {TypeKind::Bool, {}}; }
  [[nodiscard]] static Type Void() { return {TypeKind::Void, {}}; }
  [[nodiscard]] static Type Unknown() { return {TypeKind::Unknown, {}}; }
  [[nodiscard]] static Type Class(std::string name) {
    return {TypeKind::Class, std::move(name)};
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
