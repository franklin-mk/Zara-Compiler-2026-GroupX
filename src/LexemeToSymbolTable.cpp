#include "LexemeToSymbolTable.hpp"

#include <algorithm>

namespace LST {

bool storesLexemeInSymbolTable(TokenType type) noexcept {
  return std::ranges::find(shouldAddLexemesToSymbolTable, type) !=
         shouldAddLexemesToSymbolTable.end();
}

} // namespace LST
