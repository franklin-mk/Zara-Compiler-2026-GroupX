#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <meta>
#include <optional>
#include <print>
#include <sstream>
#include <string>
#include <string_view>

#include "LexemeToSymbolTable.hpp"
#include "Lexer.hpp"
#include "Parser/PrettyPrintor.hpp"
#include "BUParser.hpp"
#include "LexemeToSymbolTable.hpp"
#include "Lexer.hpp"
#include "Parser/PrettyPrintor.hpp"
#include "SemanticAnalyzer.hpp"
#include "TDParser.hpp"
#include "TokenType.hpp"

namespace {

enum class ParserChoice {
  TopDown,
  BottomUp,
};

[[nodiscard]] std::optional<ParserChoice>
resolveParserChoice(int argumentCount, char *argumentValues[]) {
  ParserChoice parserChoice = ParserChoice::BottomUp;
  for (int argumentIndex = 1; argumentIndex < argumentCount; ++argumentIndex) {
    const std::string_view argument(argumentValues[argumentIndex]);
    if (argument == "--parser=td") {
      parserChoice = ParserChoice::TopDown;
    } else if (argument == "--parser=bu") {
      parserChoice = ParserChoice::BottomUp;
    } else {
      std::println(stderr,
                   "Unknown argument: {}. Usage: zara_compiler "
                   "[--parser=td|--parser=bu]",
                   argument);
      return std::nullopt;
    }
  }
  return parserChoice;
}

template <typename Enum>
constexpr size_t enumeratorCount =
    std::define_static_array(std::meta::enumerators_of(^^Enum)).size();

template <typename Enum, std::size_t... Indices>
constexpr std::array<std::pair<Enum, std::string_view>, enumeratorCount<Enum>>
buildEnumNames(std::index_sequence<Indices...>) {
  constexpr auto enumerators =
      std::define_static_array(std::meta::enumerators_of(^^Enum));
  return std::array{std::make_pair(
      [:enumerators[Indices]:], std::meta::identifier_of(enumerators[Indices]))...};
  return std::array{
      std::make_pair([:enumerators[Indices]:], std::meta::identifier_of(
                                                   enumerators[Indices]))...};
}

constexpr auto tokenTypeNames = buildEnumNames<TokenType>(
    std::make_index_sequence<enumeratorCount<TokenType>>());

[[nodiscard]] constexpr std::string_view tokenTypeToName(TokenType tokenType) {
  const auto iter = std::ranges::find_if(
      tokenTypeNames,
      [tokenType](const auto &entry) { return entry.first == tokenType; });
  return iter != tokenTypeNames.end() ? iter->second : std::string_view{"UNKNOWN"};
  const auto iter =
      std::ranges::find_if(tokenTypeNames, [tokenType](const auto &entry) {
        return entry.first == tokenType;
      });
  return iter != tokenTypeNames.end() ? iter->second
                                      : std::string_view{"UNKNOWN"};
}

[[nodiscard]] std::filesystem::path findDemosDirectory() {
  for (const auto *candidate : {"../demos/", "demos/"}) {
    auto path = std::filesystem::absolute(candidate);
    if (std::filesystem::exists(path)) {
      return path;
    }
  }
  return {};
}

[[nodiscard]] std::string readFileContents(const std::filesystem::path &path) {
  std::ifstream fileStream(path);
  std::ostringstream buffer;
  buffer << fileStream.rdbuf();
  return buffer.str();
}

} // namespace

int main() {
int main(int argumentCount, char *argumentValues[]) {
  const std::optional<ParserChoice> parserChoice =
      resolveParserChoice(argumentCount, argumentValues);
  if (!parserChoice.has_value()) {
    return 2;
  }

  const std::filesystem::path demosDirectory = findDemosDirectory();
  if (demosDirectory.empty()) {
    std::println(stderr, "Could not locate demos directory.");
    return 1;
  }

  constexpr bool shouldPrintLexerTokens = false;
  bool anySemanticErrors = false;

  for (const auto &demoDirectoryEntry :
       std::filesystem::directory_iterator{demosDirectory}) {
    if (!std::filesystem::is_regular_file(demoDirectoryEntry)) {
      std::println("Skipping {}:", demoDirectoryEntry.path().string());
      continue;
    }

    const std::string sourceCode = readFileContents(demoDirectoryEntry.path());
    std::println("File path: {}", demoDirectoryEntry.path().string());

    Lexer lexer(sourceCode);
    const auto lexResult = lexer.lex();
    if (!lexResult.has_value()) {
      std::println("Lexical analysis failed for: {}\n",
                   demoDirectoryEntry.path().filename().string());
      continue;
    }

    const auto &tokens = lexResult->tokens;
    const auto &symbolTable = lexResult->symTable;
    if (shouldPrintLexerTokens) {
      for (const auto &token : tokens) {
        std::println("[{}:{}] TYPE = {}", token.line, token.column,
                     tokenTypeToName(token.type));
        if (LST::storesLexemeInSymbolTable(token.type)) {
          std::println("String from the symbol table = {}",
                       symbolTable[token.index.value()]);
        }
      }
    }

    TDParser parser(tokens, symbolTable);
    ProgramPtr parsedProgram = parser.parse();
    if (!parsedProgram) {
      std::println("Syntax analysis failed for: {}\n",
                   demoDirectoryEntry.path().filename().string());
    } else {
    const auto processParseResult = [&](auto &parser) {
      ProgramPtr parsedProgram = parser.parse();
      if (!parsedProgram) {
        std::println("Syntax analysis failed for: {}\n",
                     demoDirectoryEntry.path().filename().string());
        return;
      }
      std::println("Syntax tree for {}:",
                   demoDirectoryEntry.path().filename().string());
      PrettyPrintor prettyPrintor;
      prettyPrintor.print(parsedProgram);
      std::println("");
    }
  }

  return 0;

      zara::semantic::SemanticAnalyzer analyzer;
      analyzer.analyze(*parsedProgram);
      if (analyzer.hasErrors()) {
        anySemanticErrors = true;
        std::println("Semantic analysis failed for: {} ({} error(s))\n",
                     demoDirectoryEntry.path().filename().string(),
                     analyzer.errors().size());
      } else {
        std::println("Semantic analysis passed for: {}\n",
                     demoDirectoryEntry.path().filename().string());
      }
    };

    if (*parserChoice == ParserChoice::TopDown) {
      TDParser parser(tokens, symbolTable);
      processParseResult(parser);
    } else {
      BUParser parser(tokens, symbolTable);
      processParseResult(parser);
    }
  }

  return anySemanticErrors ? 1 : 0;
}
