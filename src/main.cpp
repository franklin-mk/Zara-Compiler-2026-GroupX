#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <meta>
#include <print>
#include <sstream>
#include <string>

#include "LexemeToSymbolTable.hpp"
#include "Lexer.hpp"
#include "TokenType.hpp"

constexpr size_t numberOfTokenTypes =
    std::define_static_array(std::meta::enumerators_of(^^TokenType)).size();

template <typename Enum, std::size_t... Is>
constexpr std::array<std::pair<TokenType, std::string_view>, numberOfTokenTypes>
getTokenTypeNames(std::index_sequence<Is...>) {
  constexpr auto enumerators =
      std::define_static_array(std::meta::enumerators_of(^^Enum));
  return std::array{
      std::make_pair([:enumerators[Is]:], std::meta::identifier_of(
                                              enumerators[Is]))...};
};

constexpr auto tokenTypeNames = getTokenTypeNames<TokenType>(
    std::make_index_sequence<numberOfTokenTypes>());

const std::string_view getTokenTypeName(TokenType type) {
  const auto iter = std::ranges::find_if(
      tokenTypeNames.begin(), tokenTypeNames.end(),
      [type](std::pair<TokenType, std::string_view> typewithname) {
        if (typewithname.first == type) {
          return true;
        }
        return false;
      });
  return (*iter).second;
}

int main() {
  std::filesystem::path demosPath = std::filesystem::absolute("../demos/");

  if (!std::filesystem::exists(demosPath)) {
    std::println(stderr, "Could not locate demos directory.");
    return 1;
  }

  for (const auto &directoryEntry :
       std::filesystem::directory_iterator{demosPath}) {
    if (std::filesystem::is_regular_file(directoryEntry)) {

      std::string fileContents{};
      std::string line{};
      std::ifstream file(directoryEntry.path());
      while (std::getline(file, line)) {
        fileContents += line + '\n';
      }

      std::println("File path: {}", directoryEntry.path().string());
      Lexer lexer(fileContents);
      const auto result = lexer.lex();
      if (!result.has_value()) {
        std::println("Lexical analysis failed for: {}\n",
                     directoryEntry.path().filename().string());
        continue;
      }

      const auto tokens = result->tokens;
      const auto symbolTable = result->symTable;
      for (size_t i = 0; i < tokens.size(); i++) {
        std::println("[{}:{}] TYPE = {}", tokens[i].line, tokens[i].column,
                     getTokenTypeName(tokens[i].type));
        if (const auto iter = std::ranges::find(
                LST::shouldAddLexemesToSymbolTable.begin(),
                LST::shouldAddLexemesToSymbolTable.end(), tokens[i].type);
            iter != LST::shouldAddLexemesToSymbolTable.end()) {
          size_t index = tokens[i].index.value();
          std::println("String from the symbol table = {}", symbolTable[index]);
        }
      }

    } else {
      std::println("Skipping {}:", directoryEntry.path().string());
    }
  }

  return 0;
}
