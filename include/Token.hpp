#ifndef TOKEN_HPP
#define TOKEN_HPP

#include <cstddef>
#include <optional>

#include "TokenType.hpp"

struct Token {
  TokenType type;
  std::optional<size_t> index;
  size_t line{1};
  size_t column{1};
};

#endif // TOKEN_HPP
