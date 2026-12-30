#ifndef NATIVE_TEST_HELPERS_HPP
#define NATIVE_TEST_HELPERS_HPP

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <gtest/gtest.h>

#include "CodeGen/X86Generator.hpp"
#include "Opt/TACOptimizer.hpp"
#include "ParserTestHelpers.hpp"
#include "SDT/SDTTranslator.hpp"
#include "SemanticAnalyzer.hpp"

#ifndef ZARA_AS_EXECUTABLE
#define ZARA_AS_EXECUTABLE "as"
#endif

#ifndef ZARA_LD_EXECUTABLE
#define ZARA_LD_EXECUTABLE "ld"
#endif

#ifndef ZARA_COMPILER_EXECUTABLE
#define ZARA_COMPILER_EXECUTABLE "zara_compiler"
#endif

namespace zara_test::native {

[[nodiscard]] inline std::string shellQuote(const std::string &text) {
  std::string out = "'";
  for (const char c : text) {
    if (c == '\'') {
      out += "'\\''";
    } else {
      out += c;
    }
  }
  out += "'";
  return out;
}

[[nodiscard]] inline bool commandSucceeded(int status) {
  if (status == -1) {
    return false;
  }
#ifdef _WIN32
  return status == 0;
#else
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

[[nodiscard]] inline std::filesystem::path
makeUniqueTempDir(std::string_view tag) {
  static std::atomic<int> counter{0};
  const int id = counter.fetch_add(1);
  long long pid = 0;
#ifndef _WIN32
  pid = static_cast<long long>(::getpid());
#endif
  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() /
      ("zara_native_" + std::string(tag) + "_" + std::to_string(pid) + "_" +
       std::to_string(id));
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir);
  return dir;
}

struct CompiledProgram {
  std::string assembly;
  std::vector<zara::sdt::IRInstruction> code;
  bool semanticallyValid{false};
};

// Parses (with both parsers), runs semantic analysis and SDT, and generates
// native x86-64 assembly. When `optimize` is set, TACOptimizer runs first.
[[nodiscard]] inline CompiledProgram
compileSource(std::string_view source, bool optimize = false) {
  CompiledProgram out;
  auto parsed = expectValidParse(source);
  if (!parsed) {
    return out;
  }

  zara::semantic::SemanticAnalyzer analyzer;
  testing::internal::CaptureStderr();
  analyzer.analyze(*parsed);
  (void)testing::internal::GetCapturedStderr();
  out.semanticallyValid = !analyzer.hasErrors();
  if (analyzer.hasErrors()) {
    return out;
  }

  zara::sdt::SDTTranslator translator;
  out.code = translator.translate(*parsed).code;
  if (optimize) {
    zara::opt::OptimizationStats stats;
    out.code = zara::opt::TACOptimizer::optimize(out.code, stats);
  }
  out.assembly = zara::codegen::X86Generator::generate(
      out.code, analyzer.context(), parsed.get());
  return out;
}

struct NativeRunResult {
  bool assembled{false};
  bool linked{false};
  int exitCode{-1};
  int rawStatus{-1};
  std::string asStderr;
  std::string ldStderr;
  std::string stdoutText;
  std::string stderrText;
};

[[nodiscard]] inline std::string readWholeFile(const std::filesystem::path &p) {
  std::ifstream in(p, std::ios::binary);
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

[[nodiscard]] inline NativeRunResult
assembleLinkAndRun(const std::string &assembly,
                   std::string_view tag = "prog") {
  NativeRunResult result;
  const std::filesystem::path dir = makeUniqueTempDir(tag);
  const std::filesystem::path asmPath = dir / "prog.s";
  const std::filesystem::path objPath = dir / "prog.o";
  const std::filesystem::path exePath = dir / "prog";
  const std::filesystem::path outPath = dir / "stdout.txt";
  const std::filesystem::path errPath = dir / "stderr.txt";

  {
    std::ofstream out(asmPath, std::ios::binary | std::ios::trunc);
    out << assembly;
  }

  const std::filesystem::path asErrPath = dir / "as_stderr.txt";
  const std::filesystem::path ldErrPath = dir / "ld_stderr.txt";
  const std::string asCmd =
      shellQuote(ZARA_AS_EXECUTABLE) +
      " -march=nocona -o " + shellQuote(objPath.string()) + " " +
      shellQuote(asmPath.string()) + " 2> " + shellQuote(asErrPath.string());
  result.assembled = commandSucceeded(std::system(asCmd.c_str()));
  result.asStderr = readWholeFile(asErrPath);
  if (result.assembled) {
    const std::string ldCmd =
        shellQuote(ZARA_LD_EXECUTABLE) +
        " -m elf_x86_64 -o " + shellQuote(exePath.string()) + " " +
        shellQuote(objPath.string()) + " 2> " + shellQuote(ldErrPath.string());
    result.linked = commandSucceeded(std::system(ldCmd.c_str()));
    result.ldStderr = readWholeFile(ldErrPath);
  }

  if (result.linked) {
    const std::string runCmd = shellQuote(exePath.string()) + " > " +
                               shellQuote(outPath.string()) + " 2> " +
                               shellQuote(errPath.string());
    result.rawStatus = std::system(runCmd.c_str());
#ifdef _WIN32
    result.exitCode = result.rawStatus;
#else
    if (WIFEXITED(result.rawStatus)) {
      result.exitCode = WEXITSTATUS(result.rawStatus);
    } else if (WIFSIGNALED(result.rawStatus)) {
      result.exitCode = 128 + WTERMSIG(result.rawStatus);
    }
#endif
    result.stdoutText = readWholeFile(outPath);
    result.stderrText = readWholeFile(errPath);
  }

  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  return result;
}

[[nodiscard]] inline NativeRunResult
runSourceNative(std::string_view source, bool optimize = false) {
  const CompiledProgram compiled = compileSource(source, optimize);
  EXPECT_TRUE(compiled.semanticallyValid) << source;
  return assembleLinkAndRun(compiled.assembly);
}

} // namespace zara_test::native

#endif // NATIVE_TEST_HELPERS_HPP
