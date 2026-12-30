#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#ifndef _WIN32
#include <sys/wait.h>
#endif

#include <gtest/gtest.h>

#include "CodeGen/TACInterpreter.hpp"
#include "NativeTestHelpers.hpp"

namespace {

using zara_test::native::assembleLinkAndRun;
using zara_test::native::compileSource;
using zara_test::native::makeUniqueTempDir;
using zara_test::native::runSourceNative;
using zara_test::native::shellQuote;

void expectExactAssembly(std::string_view source,
                         const std::string &expectedAssembly,
                         bool optimize = false) {
  const auto compiled = compileSource(source, optimize);
  ASSERT_TRUE(compiled.semanticallyValid) << "Semantic errors in:\n" << source;
  EXPECT_EQ(compiled.assembly, expectedAssembly);
}

void expectNativeExit(std::string_view source, int expectedExit,
                      bool optimize = false) {
  const auto compiled = compileSource(source, optimize);
  ASSERT_TRUE(compiled.semanticallyValid) << source;
  const auto run = assembleLinkAndRun(compiled.assembly);
  EXPECT_TRUE(run.assembled) << run.asStderr << "\nAssembly:\n"
                            << compiled.assembly;
  EXPECT_TRUE(run.linked) << run.ldStderr;
  EXPECT_EQ(run.exitCode, expectedExit) << "stderr:\n" << run.stderrText;
}

[[nodiscard]] int runCommandExit(const std::string &command) {
  const int status = std::system((command + " > /dev/null 2>&1").c_str());
#ifdef _WIN32
  return status;
#else
  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  return -1;
#endif
}

} // namespace

TEST(X86GeneratorTests, EmptyProgramEmitsMinimalStartStub) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    xor edi, edi
    mov eax, 60
    syscall
.section .note.GNU-stack,"",@progbits
)";
  expectExactAssembly("", expected);
  expectNativeExit("", 0);
}

TEST(X86GeneratorTests, AssignsIntegerLiteralToGlobalVariable) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    mov rax, 0
    mov rdx, 7
    mov QWORD PTR [rip + zara_global_x], rax
    mov QWORD PTR [rip + zara_global_x + 8], rdx
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_x:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExactAssembly("int x = 7;", expected);
  expectNativeExit("int x = 7;", 0);
}

TEST(X86GeneratorTests, AddsTwoVariablesThroughTemporary) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
    mov rax, 0
    mov rdx, 10
    mov QWORD PTR [rip + zara_global_a], rax
    mov QWORD PTR [rip + zara_global_a + 8], rdx
    mov rax, 0
    mov rdx, 32
    mov QWORD PTR [rip + zara_global_b], rax
    mov QWORD PTR [rip + zara_global_b + 8], rdx
    mov rax, QWORD PTR [rip + zara_global_a]
    mov rdx, QWORD PTR [rip + zara_global_a + 8]
    mov r8, QWORD PTR [rip + zara_global_b]
    mov r9, QWORD PTR [rip + zara_global_b + 8]
    cmp rax, 1
    je .Lbin0_float
    cmp r8, 1
    je .Lbin0_float
    add rdx, r9
    mov QWORD PTR [rbp - 16], 0
    mov QWORD PTR [rbp - 8], rdx
    jmp .Lbin0_end
.Lbin0_float:
    cmp rax, 1
    jne .Lbin0_lhs_int
    movq xmm0, rdx
    jmp .Lbin0_lhs_ready
.Lbin0_lhs_int:
    cvtsi2sd xmm0, rdx
.Lbin0_lhs_ready:
    cmp r8, 1
    jne .Lbin0_rhs_int
    movq xmm1, r9
    jmp .Lbin0_rhs_ready
.Lbin0_rhs_int:
    cvtsi2sd xmm1, r9
.Lbin0_rhs_ready:
    addsd xmm0, xmm1
    mov QWORD PTR [rbp - 16], 1
    movq QWORD PTR [rbp - 8], xmm0
.Lbin0_end:
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov QWORD PTR [rip + zara_global_c], rax
    mov QWORD PTR [rip + zara_global_c + 8], rdx
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_a:
    .zero 16
zara_global_b:
    .zero 16
zara_global_c:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  const std::string source = "int a = 10; int b = 32; int c = a + b;";
  expectExactAssembly(source, expected);

  const auto run = runSourceNative(source);
  EXPECT_TRUE(run.assembled) << run.asStderr;
  EXPECT_TRUE(run.linked) << run.ldStderr;
  EXPECT_EQ(run.exitCode, 0);

  // Cross-check computed global value with the TAC interpreter.
  auto parsed = zara_test::expectValidParse(source);
  zara::semantic::SemanticAnalyzer analyzer;
  analyzer.analyze(*parsed);
  zara::sdt::SDTTranslator translator;
  zara::codegen::TACInterpreter vm;
  vm.execute(translator.translate(*parsed).code,
             analyzer.context().classHierarchy());
  EXPECT_EQ(vm.getInt("c"), std::optional<int64_t>(42));
}

TEST(X86GeneratorTests, ChainedAdditionsAllocateStackTemporariesInOrder) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    mov rax, 0
    mov rdx, 1
    mov QWORD PTR [rip + zara_global_a], rax
    mov QWORD PTR [rip + zara_global_a + 8], rdx
    mov rax, 0
    mov rdx, 2
    mov QWORD PTR [rip + zara_global_b], rax
    mov QWORD PTR [rip + zara_global_b + 8], rdx
    mov rax, QWORD PTR [rip + zara_global_a]
    mov rdx, QWORD PTR [rip + zara_global_a + 8]
    mov r8, QWORD PTR [rip + zara_global_b]
    mov r9, QWORD PTR [rip + zara_global_b + 8]
    cmp rax, 1
    je .Lbin0_float
    cmp r8, 1
    je .Lbin0_float
    add rdx, r9
    mov QWORD PTR [rbp - 16], 0
    mov QWORD PTR [rbp - 8], rdx
    jmp .Lbin0_end
.Lbin0_float:
    cmp rax, 1
    jne .Lbin0_lhs_int
    movq xmm0, rdx
    jmp .Lbin0_lhs_ready
.Lbin0_lhs_int:
    cvtsi2sd xmm0, rdx
.Lbin0_lhs_ready:
    cmp r8, 1
    jne .Lbin0_rhs_int
    movq xmm1, r9
    jmp .Lbin0_rhs_ready
.Lbin0_rhs_int:
    cvtsi2sd xmm1, r9
.Lbin0_rhs_ready:
    addsd xmm0, xmm1
    mov QWORD PTR [rbp - 16], 1
    movq QWORD PTR [rbp - 8], xmm0
.Lbin0_end:
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov r8, 0
    mov r9, 40
    cmp rax, 1
    je .Lbin1_float
    cmp r8, 1
    je .Lbin1_float
    add rdx, r9
    mov QWORD PTR [rbp - 32], 0
    mov QWORD PTR [rbp - 24], rdx
    jmp .Lbin1_end
.Lbin1_float:
    cmp rax, 1
    jne .Lbin1_lhs_int
    movq xmm0, rdx
    jmp .Lbin1_lhs_ready
.Lbin1_lhs_int:
    cvtsi2sd xmm0, rdx
.Lbin1_lhs_ready:
    cmp r8, 1
    jne .Lbin1_rhs_int
    movq xmm1, r9
    jmp .Lbin1_rhs_ready
.Lbin1_rhs_int:
    cvtsi2sd xmm1, r9
.Lbin1_rhs_ready:
    addsd xmm0, xmm1
    mov QWORD PTR [rbp - 32], 1
    movq QWORD PTR [rbp - 24], xmm0
.Lbin1_end:
    mov rax, QWORD PTR [rbp - 32]
    mov rdx, QWORD PTR [rbp - 24]
    mov QWORD PTR [rip + zara_global_c], rax
    mov QWORD PTR [rip + zara_global_c + 8], rdx
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_a:
    .zero 16
zara_global_b:
    .zero 16
zara_global_c:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  const std::string source = "int a = 1; int b = 2; int c = a + b + 40;";
  expectExactAssembly(source, expected);
  expectNativeExit("int a = 1; int b = 2; int c = a + b + 40; return c;", 43);
}

TEST(X86GeneratorTests, UninitializedVariablesAreZeroAndBssIsSorted) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    mov rax, QWORD PTR [rip + zara_global_z]
    mov rdx, QWORD PTR [rip + zara_global_z + 8]
    mov r8, QWORD PTR [rip + zara_global_a]
    mov r9, QWORD PTR [rip + zara_global_a + 8]
    cmp rax, 1
    je .Lbin0_float
    cmp r8, 1
    je .Lbin0_float
    add rdx, r9
    mov QWORD PTR [rbp - 16], 0
    mov QWORD PTR [rbp - 8], rdx
    jmp .Lbin0_end
.Lbin0_float:
    cmp rax, 1
    jne .Lbin0_lhs_int
    movq xmm0, rdx
    jmp .Lbin0_lhs_ready
.Lbin0_lhs_int:
    cvtsi2sd xmm0, rdx
.Lbin0_lhs_ready:
    cmp r8, 1
    jne .Lbin0_rhs_int
    movq xmm1, r9
    jmp .Lbin0_rhs_ready
.Lbin0_rhs_int:
    cvtsi2sd xmm1, r9
.Lbin0_rhs_ready:
    addsd xmm0, xmm1
    mov QWORD PTR [rbp - 16], 1
    movq QWORD PTR [rbp - 8], xmm0
.Lbin0_end:
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov r8, 0
    mov r9, 7
    cmp rax, 1
    je .Lbin1_float
    cmp r8, 1
    je .Lbin1_float
    add rdx, r9
    mov QWORD PTR [rbp - 32], 0
    mov QWORD PTR [rbp - 24], rdx
    jmp .Lbin1_end
.Lbin1_float:
    cmp rax, 1
    jne .Lbin1_lhs_int
    movq xmm0, rdx
    jmp .Lbin1_lhs_ready
.Lbin1_lhs_int:
    cvtsi2sd xmm0, rdx
.Lbin1_lhs_ready:
    cmp r8, 1
    jne .Lbin1_rhs_int
    movq xmm1, r9
    jmp .Lbin1_rhs_ready
.Lbin1_rhs_int:
    cvtsi2sd xmm1, r9
.Lbin1_rhs_ready:
    addsd xmm0, xmm1
    mov QWORD PTR [rbp - 32], 1
    movq QWORD PTR [rbp - 24], xmm0
.Lbin1_end:
    mov rax, QWORD PTR [rbp - 32]
    mov rdx, QWORD PTR [rbp - 24]
    cmp rax, 1
    jne .Lret0_int
    movq xmm0, rdx
    cvttsd2si rdi, xmm0
    jmp .Lret0_exit
.Lret0_int:
    mov rdi, rdx
.Lret0_exit:
    mov eax, 60
    syscall
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_a:
    .zero 16
zara_global_z:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  const std::string source = "int z; int a; return z + a + 7;";
  expectExactAssembly(source, expected);
  expectNativeExit(source, 7);
}

TEST(X86GeneratorTests, LargeInt64ImmediateUsesMovabsAndReassignment) {
  expectNativeExit("int a = 4294967296; a = a + 45; return a;", 45);
  expectNativeExit("int a = 2147483648; a = a + 1; return a;", 1);
}

TEST(X86GeneratorTests, TopLevelReturnExitsWithValueAndEmptyReturnExitsZero) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    mov rax, 0
    mov rdx, 42
    cmp rax, 1
    jne .Lret0_int
    movq xmm0, rdx
    cvttsd2si rdi, xmm0
    jmp .Lret0_exit
.Lret0_int:
    mov rdi, rdx
.Lret0_exit:
    mov eax, 60
    syscall
    xor edi, edi
    mov eax, 60
    syscall
.section .note.GNU-stack,"",@progbits
)";
  expectExactAssembly("return 42;", expected);
  expectNativeExit("return 42;", 42);
  expectNativeExit("return;", 0);
}

TEST(X86GeneratorTests, FloatLiteralsAndMixedIntFloatAdditionUseSse2) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
    mov rax, 1
    movabs rdx, 0x3ff8000000000000
    mov QWORD PTR [rip + zara_global_f], rax
    mov QWORD PTR [rip + zara_global_f + 8], rdx
    mov rax, QWORD PTR [rip + zara_global_f]
    mov rdx, QWORD PTR [rip + zara_global_f + 8]
    mov r8, 1
    movabs r9, 0x4002000000000000
    cmp rax, 1
    je .Lbin0_float
    cmp r8, 1
    je .Lbin0_float
    add rdx, r9
    mov QWORD PTR [rbp - 16], 0
    mov QWORD PTR [rbp - 8], rdx
    jmp .Lbin0_end
.Lbin0_float:
    cmp rax, 1
    jne .Lbin0_lhs_int
    movq xmm0, rdx
    jmp .Lbin0_lhs_ready
.Lbin0_lhs_int:
    cvtsi2sd xmm0, rdx
.Lbin0_lhs_ready:
    cmp r8, 1
    jne .Lbin0_rhs_int
    movq xmm1, r9
    jmp .Lbin0_rhs_ready
.Lbin0_rhs_int:
    cvtsi2sd xmm1, r9
.Lbin0_rhs_ready:
    addsd xmm0, xmm1
    mov QWORD PTR [rbp - 16], 1
    movq QWORD PTR [rbp - 8], xmm0
.Lbin0_end:
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    cmp rax, 1
    jne .Lret0_int
    movq xmm0, rdx
    cvttsd2si rdi, xmm0
    jmp .Lret0_exit
.Lret0_int:
    mov rdi, rdx
.Lret0_exit:
    mov eax, 60
    syscall
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_f:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExactAssembly("float f = 1.5; return f + 2.25;", expected);
  expectNativeExit("float f = 1.5; return f + 2.25;", 3);
  expectNativeExit("int a = 5; float b = 1.5; return a + b;", 6);
  expectNativeExit("int a = 5; float b = 1.5; return b + a;", 6);
}

TEST(X86GeneratorTests, OptimizedTacIsLoweredAndExecuted) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
    mov rax, 0
    mov rdx, 14
    mov QWORD PTR [rbp - 16], rax
    mov QWORD PTR [rbp - 8], rdx
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov QWORD PTR [rip + zara_global_a], rax
    mov QWORD PTR [rip + zara_global_a + 8], rdx
    mov rax, QWORD PTR [rip + zara_global_a]
    mov rdx, QWORD PTR [rip + zara_global_a + 8]
    cmp rax, 1
    jne .Lret0_int
    movq xmm0, rdx
    cvttsd2si rdi, xmm0
    jmp .Lret0_exit
.Lret0_int:
    mov rdi, rdx
.Lret0_exit:
    mov eax, 60
    syscall
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_a:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExactAssembly("int a = 2 + 3 * 4; return a;", expected, true);
  expectNativeExit("int a = 2 + 3 * 4; return a;", 14, true);
}

TEST(X86GeneratorTests, CliBuildsNativeExecutableWithDashOAndLongOptions) {
  const std::filesystem::path dir = makeUniqueTempDir("cli");
  const std::filesystem::path src = dir / "sample.zara";
  {
    std::ofstream out(src);
    out << "int a = 20; int b = 22; int c = a + b; return c;\n";
  }

  const std::string compiler = shellQuote(ZARA_COMPILER_EXECUTABLE);
  const std::filesystem::path exe1 = dir / "prog_one";
  const std::string cmd1 = compiler + " -o " + shellQuote(exe1.string()) + " " +
                           shellQuote(src.string());
  ASSERT_EQ(runCommandExit(cmd1), 0);
  EXPECT_TRUE(std::filesystem::exists(exe1));
  EXPECT_FALSE(std::filesystem::exists(exe1.string() + ".o"));
  EXPECT_FALSE(std::filesystem::exists(exe1.string() + ".s"));
  EXPECT_EQ(runCommandExit(shellQuote(exe1.string())), 42);

  const std::filesystem::path exe2 = dir / "my prog"; // exercises shell quoting
  const std::string cmd2 = compiler + " --output=" + shellQuote(exe2.string()) +
                           " " + shellQuote(src.string());
  ASSERT_EQ(runCommandExit(cmd2), 0);
  EXPECT_EQ(runCommandExit(shellQuote(exe2.string())), 42);

  const std::filesystem::path exe3 = dir / "prog_three";
  const std::string cmd3 = compiler + " --optimize --output " +
                           shellQuote(exe3.string()) + " " +
                           shellQuote(src.string());
  ASSERT_EQ(runCommandExit(cmd3), 0);
  EXPECT_EQ(runCommandExit(shellQuote(exe3.string())), 42);

  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}

TEST(X86GeneratorTests, CliEmitAssemblyWritesExactAssemblyAndValidatesUsage) {
  const std::filesystem::path dir = makeUniqueTempDir("cli_s");
  const std::filesystem::path input = dir / "hello.zara";
  {
    std::ofstream out(input);
    out << "int x = 7;";
  }

  const std::filesystem::path asmOut = dir / "custom name.s";
  const std::string cmd = shellQuote(ZARA_COMPILER_EXECUTABLE) + " -S -o " +
                          shellQuote(asmOut.string()) + " " +
                          shellQuote(input.string());
  ASSERT_EQ(runCommandExit(cmd), 0);
  EXPECT_EQ(zara_test::native::readWholeFile(asmOut),
            compileSource("int x = 7;").assembly);

  // Default -S output path is <stem>.s inside the working directory.
  const std::string cmdDefault = "(cd " + shellQuote(dir.string()) + " && " +
                                 shellQuote(ZARA_COMPILER_EXECUTABLE) + " -S " +
                                 shellQuote(input.string()) + ")";
  ASSERT_EQ(runCommandExit(cmdDefault), 0);
  EXPECT_TRUE(std::filesystem::exists(dir / "hello.s"));

  // -o with multiple input files must fail cleanly.
  const std::filesystem::path input2 = dir / "other.zara";
  {
    std::ofstream out(input2);
    out << "int y = 1;";
  }
  const std::filesystem::path neverMade = dir / "never";
  const std::string badCmd =
      shellQuote(ZARA_COMPILER_EXECUTABLE) + " -o " +
      shellQuote(neverMade.string()) + " " + shellQuote(input.string()) + " " +
      shellQuote(input2.string());
  EXPECT_NE(runCommandExit(badCmd), 0);
  EXPECT_FALSE(std::filesystem::exists(neverMade));

  // Missing -o argument and unknown options fail; --help succeeds.
  EXPECT_NE(runCommandExit(shellQuote(ZARA_COMPILER_EXECUTABLE) + " -o"), 0);
  EXPECT_NE(runCommandExit(shellQuote(ZARA_COMPILER_EXECUTABLE) + " --bogus-flag"), 0);
  EXPECT_EQ(runCommandExit(shellQuote(ZARA_COMPILER_EXECUTABLE) + " --help"), 0);

  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
}
