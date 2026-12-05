#ifndef KEYWORDS_HPP
#define KEYWORDS_HPP

#include <flat_map>
#include <string>

#include "TokenType.hpp"

namespace Core {

    const static std::flat_map<std::string, TokenType> keywords = {
    {"string", TokenType::STRINGKW},   {"float", TokenType::FLOATKW},
    {"int", TokenType::INTEGERKW},     {"array", TokenType::ARRAYKW},
    {"stack", TokenType::STACKKW},     {"if", TokenType::IF},
    {"else", TokenType::ELSE},         {"do", TokenType::DO},
    {"while", TokenType::WHILE},       {"for", TokenType::FOR},
    {"function", TokenType::FUNCTION}, {"return", TokenType::RETURN},
    {"class", TokenType::CLASS},       {"new", TokenType::NEW},
    {"extends", TokenType::EXTENDS},   {"this", TokenType::THIS}};

} // namespace Core
#endif // KEYWORDS_HPP
