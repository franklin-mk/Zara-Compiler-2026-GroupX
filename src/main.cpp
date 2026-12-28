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
#include <vector>

#include "BUParser.hpp"
#include "CodeGen/TACInterpreter.hpp"
#include "LexemeToSymbolTable.hpp"
#include "Lexer.hpp"
#include "Opt/TACOptimizer.hpp"
#include "Parser/PrettyPrintor.hpp"
#include "SDT/SDTAttributes.hpp"
#include "SDT/SDTTranslator.hpp"
#include "SemanticAnalyzer.hpp"
#include "TDParser.hpp"
#include "TokenType.hpp"

namespace {

enum class ParserChoice {
  TopDown,
  BottomUp,
};

struct CliOptions {
  ParserChoice parserChoice = ParserChoice::BottomUp;
  bool runInterpreter = false;
  bool optimize = false;
  std::vector<std::filesystem::path> inputFiles;
};

[[nodiscard]] std::optional<CliOptions>
parseCliOptions(int argumentCount, char *argumentValues[]) {
  CliOptions options;
  for (int argumentIndex = 1; argumentIndex < argumentCount; ++argumentIndex) {
    const std::string_view argument(argumentValues[argumentIndex]);
    if (argument == "--parser=td") {
      options.parserChoice = ParserChoice::TopDown;
    } else if (argument == "--parser=bu") {
      options.parserChoice = ParserChoice::BottomUp;
    } else if (argument == "--run") {
      options.runInterpreter = true;
    } else if (argument == "--optimize") {
      options.optimize = true;
    } else if (argument == "--help" || argument == "-h") {
      std::println("Usage: zara_compiler [--parser=td|--parser=bu] [--run] "
                   "[--optimize] [file1.zara ...]");
      return std::nullopt;
    } else if (argument.starts_with('-')) {
      std::println(stderr,
                   "Unknown option: {}. Usage: zara_compiler "
                   "[--parser=td|--parser=bu] [--run] [--optimize] "
                   "[file1.zara ...]",
                   argument);
      return std::nullopt;
    } else {
      options.inputFiles.emplace_back(argument);
    }
  }
  return options;
}

template <typename Enum>
constexpr size_t enumeratorCount =
    std::define_static_array(std::meta::enumerators_of(^^Enum)).size();

template <typename Enum, std::size_t... Indices>
constexpr std::array<std::pair<Enum, std::string_view>, enumeratorCount<Enum>>
buildEnumNames(std::index_sequence<Indices...>) {
  constexpr auto enumerators =
      std::define_static_array(std::meta::enumerators_of(^^Enum));
  return std::array{
      std::make_pair([:enumerators[Indices]:], std::meta::identifier_of(
                                                   enumerators[Indices]))...};
}

constexpr auto tokenTypeNames = buildEnumNames<TokenType>(
    std::make_index_sequence<enumeratorCount<TokenType>>());

[[nodiscard]] constexpr std::string_view tokenTypeToName(TokenType tokenType) {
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

int main(int argumentCount, char *argumentValues[]) {
  const std::optional<CliOptions> options =
      parseCliOptions(argumentCount, argumentValues);
  if (!options.has_value()) {
    return 2;
  }

  std::vector<std::filesystem::path> filesToProcess = options->inputFiles;
  if (filesToProcess.empty()) {
    const std::filesystem::path demosDirectory = findDemosDirectory();
    if (demosDirectory.empty()) {
      std::println(stderr, "Could not locate demos directory.");
      return 1;
    }
    for (const auto &entry :
         std::filesystem::directory_iterator{demosDirectory}) {
      if (std::filesystem::is_regular_file(entry)) {
        filesToProcess.push_back(entry.path());
      } else {
        std::println("Skipping {}:", entry.path().string());
      }
    }
  }

  constexpr bool shouldPrintLexerTokens = false;
  bool anyErrors = false;

  for (const auto &filePath : filesToProcess) {
    if (!std::filesystem::exists(filePath) ||
        !std::filesystem::is_regular_file(filePath)) {
      std::println(stderr, "File not found: {}", filePath.string());
      anyErrors = true;
      continue;
    }

    const std::string sourceCode = readFileContents(filePath);
    std::println("File path: {}", filePath.string());

    Lexer lexer(sourceCode);
    const auto lexResult = lexer.lex();
    if (!lexResult.has_value()) {
      std::println("Lexical analysis failed for: {}\n",
                   filePath.filename().string());
      anyErrors = true;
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

    ProgramPtr parsedProgram;
    if (options->parserChoice == ParserChoice::TopDown) {
      TDParser parser(tokens, symbolTable);
      parsedProgram = parser.parse();
    } else {
      BUParser parser(tokens, symbolTable);
      parsedProgram = parser.parse();
    }

    if (!parsedProgram) {
      std::println("Syntax analysis failed for: {}\n",
                   filePath.filename().string());
      anyErrors = true;
      continue;
    }

    PrettyPrintor prettyPrintor;
    prettyPrintor.print(parsedProgram);
    std::println("");

    zara::semantic::SemanticAnalyzer analyzer;
    analyzer.analyze(*parsedProgram);
    if (analyzer.hasErrors()) {
      anyErrors = true;
      std::println("Semantic analysis failed for: {} ({} error(s))\n",
                   filePath.filename().string(), analyzer.errors().size());
      continue;
    }

    std::println("Semantic analysis passed for: {}",
                 filePath.filename().string());
    zara::sdt::SDTTranslator translator;
    const auto sdtResult = translator.translate(*parsedProgram);
    std::println("\n\nTAC Intermediate Instructions\n");
    std::print("{}", translator.dump(sdtResult));

    std::vector<zara::sdt::IRInstruction> codeToRun = sdtResult.code;
    std::vector<zara::sdt::IRInstruction> optimized;
    if (options->optimize) {
      zara::opt::OptimizationStats stats;
      optimized = zara::opt::TACOptimizer::optimize(sdtResult.code, stats);
      std::println("--- Week 8 Optimized TAC Instructions ---");
      for (const auto &instr : optimized) {
        std::println("{}", instr.toString());
      }
      std::println(
          "Optimization: {} -> {} instructions ({} folded, {} eliminated, "
          "{} hoisted)",
          stats.instructionsBefore, stats.instructionsAfter, stats.folded,
          stats.eliminated, stats.hoisted);
      codeToRun = optimized;
    }

    if (options->runInterpreter) {
      zara::codegen::TACInterpreter vm;
      const auto ret =
          vm.execute(sdtResult.code, analyzer.context().classHierarchy());

      if (ret.has_value()) {
        std::visit([](const auto &v) { std::println("Return value: {}", v); },
                   *ret);
      } else {
        std::println("No top-level return value.");
      }

      if (options->optimize) {
        zara::codegen::TACInterpreter optimizedVm;
        const auto optimizedRet =
            optimizedVm.execute(optimized, analyzer.context().classHierarchy());
        if (optimizedRet.has_value()) {
          std::visit([](const auto &v) { std::println("Return value: {}", v); },
                     *optimizedRet);
        } else {
          std::println("No top-level return value.");
        }

        const bool match = ret.has_value() == optimizedRet.has_value() &&
                           (!ret.has_value() || *ret == *optimizedRet);
        if (!match) {
          throw std::runtime_error(
              "The result of the optimized instructions does not match with "
              "that of the gotten instructions. Aborting now");
        }
      }
    }
    std::println("");
  }

  return anyErrors ? 1 : 0;
}
