#ifndef LEXEMETOSYMBOLTABLE_HPP
#define LEXEMETOSYMBOLTABLE_HPP

#include <algorithm>
#include <array>

#include "TokenType.hpp"

namespace LST {

inline constexpr std::array shouldAddLexemesToSymbolTable{
    TokenType::INTEGERLIT,
    TokenType::FLOATLIT,
    TokenType::STRINGLIT,
    TokenType::IDENTIFIER,
};

[[nodiscard]] constexpr bool storesLexemeInSymbolTable(TokenType type) noexcept {
  return std::ranges::find(shouldAddLexemesToSymbolTable, type) !=
         shouldAddLexemesToSymbolTable.end();
}

} // namespace LST

#endif // LEXEMETOSYMBOLTABLE_HPP
