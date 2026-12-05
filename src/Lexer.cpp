#include <algorithm>
#include <cctype>
#include <print>

#include "Keywords.hpp"
#include "Lexer.hpp"

Lexer::Lexer(const std::string_view &sourceCode) : sourceCode_(sourceCode) {}

bool Lexer::isAtEnd() { return current_ >= sourceCode_.size(); }

char Lexer::current() { return sourceCode_[current_]; }

std::optional<char> Lexer::next() {
  if (current_ + 1 >= sourceCode_.size()) {
    return std::nullopt;
  }
  return sourceCode_[current_ + 1];
}

void Lexer::advance() { current_++; }

void Lexer::logError(const std::string &errorMessage) {
  hasError_ = true;
  std::println(stderr, "{}", errorMessage);
}

void Lexer::addToken(TokenType type, std::string str) {
  Token tok;
  const auto index = result_.symTable.add(str);

  tok.index = index;
  tok.type = type;
  result_.tokens.push_back(tok);
}

void Lexer::addToken(TokenType type) {
  Token tok;
  if (auto iter =
          std::ranges::find(LST::shouldAddLexemesToSymbolTable.begin(),
                            LST::shouldAddLexemesToSymbolTable.end(), type);
      iter != LST::shouldAddLexemesToSymbolTable.end()) {
    auto str = substring();
    const size_t index = result_.symTable.add(str);
    tok.index = index;
    tok.type = type;
  } else {
    tok.type = type;
    tok.index = std::nullopt;
  }
  result_.tokens.push_back(tok);
}

std::string Lexer::substring() {
  return std::string(sourceCode_.substr(start_, current_ - start_));
}

std::optional<LexerResult> Lexer::lex() {

  while (!isAtEnd()) {
    start_ = current_;

    switch (current()) {
    case '=': {
      if (next() == '=') {
        advance();
        addToken(TokenType::EQUALITY);
      } else {
        addToken(TokenType::ASSIGNMENT);
      }
    } break;
    case '*':
      addToken(TokenType::MULTIPLICATION);
      break;
    case '/':
      addToken(TokenType::DIVISION);
      break;
    case '-':
      addToken(TokenType::SUBTRACTION);
      break;
    case ';':
      addToken(TokenType::SEMICOLON);
      break;
    case '"': {
      advance(); // Consume the "
      std::string stringlit{};
      while (!isAtEnd() && current() != '"') {
        if (current() == '\\') {
          advance();
          if (current() == '\\') {
            stringlit += current();
          } else if (current() == '"') {
            stringlit += current();
          } else {
            logError("Unsupported escape sequence");
          }
        } else {
          stringlit += current();
        }
        advance();
      }
      if (isAtEnd() || current() != '"') {
        logError("Unclosed string literal");
      }
      addToken(TokenType::STRINGLIT, stringlit);
      break;
    }
    case ',':
      addToken(TokenType::COMMA);
      break;
    case '{':
      addToken(TokenType::LEFTBRACE);
      break;
    case '}':
      addToken(TokenType::RIGHTBRACE);
      break;
    default:
      if (std::isspace(current())) {
        advance();
        continue;
      } else if (std::isdigit(current())) {
        bool dotSeen = false;
        while (!isAtEnd() && (std::isdigit(current()) || current() == '.')) {
          if (current() == '.' && !dotSeen) {
            dotSeen = true;
          } else if (current() == '.' && dotSeen) {
            auto number = substring();
            logError(std::format("Extraneous '.' used in definition of the "
                                 "floating point number: {}",
                                 number));
          }
          advance();
        }
        auto iden = substring();
        if (iden.contains('.')) {
          addToken(TokenType::FLOATLIT);
        } else {
          addToken(TokenType::INTEGERLIT);
        }
        continue;
      } else if (std::isalpha(current())) {
        while (!isAtEnd() && std::isalnum(current())) {
          advance();
        }
        auto iden = substring();
        if (Core::keywords.contains(iden)) {
          addToken(Core::keywords.at(iden));
        } else {
          addToken(TokenType::IDENTIFIER);
        }
        continue;
      } else {
        logError(std::format("Unsupported character: {}", current()));
      }
    }

    advance();
  }
  addToken(TokenType::ENDOFFILE);
  if (hasError_) {
    return std::nullopt;
  }
  return result_;
}
