#ifndef LEXEMETOSYMBOLTABLE_HPP
#define LEXEMETOSYMBOLTABLE_HPP

#include <initializer_list>

#include "TokenType.hpp"

namespace LST {
const static auto shouldAddLexemesToSymbolTable = {
    TokenType::INTEGERLIT,
    TokenType::FLOATLIT,
    TokenType::STRINGLIT,
    TokenType::IDENTIFIER,
};

}

#endif // LEXEMETOSYMBOLTABLE_HPP
