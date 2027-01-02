#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "NativeTestHelpers.hpp"
#include "ParserTestHelpers.hpp"
#include "SemanticAnalyzer.hpp"

namespace {

using zara_test::native::assembleLinkAndRun;
using zara_test::native::compileSource;

void expectExit(std::string_view source, int expectedExit,
                const std::string &expectedStderr = "") {
  const auto compiled = compileSource(source);
  ASSERT_TRUE(compiled.semanticallyValid) << source;
  const auto run = assembleLinkAndRun(compiled.assembly);
  EXPECT_TRUE(run.assembled) << run.asStderr << "\nAssembly:\n"
                             << compiled.assembly;
  ASSERT_TRUE(run.linked) << run.ldStderr;
  EXPECT_EQ(run.exitCode, expectedExit) << "source: " << source;
  EXPECT_EQ(run.stderrText, expectedStderr) << "source: " << source;
}

zara::semantic::SemanticAnalyzer analyze(std::string_view source) {
  auto parse = zara_test::parseZaraSource(source, zara_test::ParserKind::TopDown);
  EXPECT_TRUE(parse.lexSucceeded) << "Lexer failed for:\n" << source;
  EXPECT_NE(parse.program, nullptr) << "Parser failed for:\n" << source
                                    << "stderr:\n" << parse.stderrOutput;
  zara::semantic::SemanticAnalyzer analyzer;
  if (parse.program) {
    testing::internal::CaptureStderr();
    analyzer.analyze(*parse.program);
    (void)testing::internal::GetCapturedStderr();
  }
  return analyzer;
}

} // namespace

TEST(X86ExternTests, ExternDeclarationParsesAndTypeChecks) {
  auto a = analyze(R"(
    extern function int syscall(int number, int arg1);
    return 0;
  )");
  EXPECT_FALSE(a.hasErrors());
  for (const auto &e : a.errors()) {
    ADD_FAILURE() << e.message;
  }
}

TEST(X86ExternTests, ExternFunctionCanBeCalledWithTypeChecking) {
  auto a = analyze(R"(
    extern function int foo(int a, int b);
    int x = foo(1, 2);
    return x;
  )");
  EXPECT_FALSE(a.hasErrors());

  auto bad = analyze(R"(
    extern function int foo(int a, int b);
    int x = foo(1, "two");
    return 0;
  )");
  ASSERT_FALSE(bad.errors().empty());
  EXPECT_EQ(bad.errors()[0].message,
            "Argument 2 of 'foo' expects 'int', got 'string'.");
}

TEST(X86ExternTests, ExternFunctionArityIsChecked) {
  auto bad = analyze(R"(
    extern function int foo(int a, int b);
    foo(1);
    return 0;
  )");
  ASSERT_FALSE(bad.errors().empty());
  EXPECT_EQ(bad.errors()[0].message,
            "Function 'foo' expects 2 argument(s), got 1.");
}

TEST(X86ExternTests, SyscallExternExitCode) {
  // Linux x86_64: syscall 60 = exit
  const std::string src = R"(
    extern function int syscall(int number, int arg1);
    syscall(60, 42);
    return 0;
  )";
  expectExit(src, 42);
}

TEST(X86ExternTests, SyscallGetPidReturnsPositive) {
  // getpid (39) should return > 0; we fold to exit code 0/1.
  const std::string src = R"(
    extern function int syscall(int number);
    int pid = syscall(39);
    if (pid > 0) { return 0; }
    return 1;
  )";
  expectExit(src, 0);
}

TEST(X86ExternTests, SyscallWriteAndExit) {
  // write(1, buf, len) to stdout then exit(0). No-op write (len 0).
  const std::string src = R"(
    extern function int syscall(int number, int a1, int a2, int a3);
    syscall(1, 1, 0, 0);
    return 0;
  )";
  expectExit(src, 0);
}

TEST(X86ExternTests, ExternDeclarationEmitsExactCallAssembly) {
  const std::string src = R"(
    extern function int my_external(int x);
    my_external(7);
    return 0;
  )";
  const auto compiled = compileSource(src);
  ASSERT_TRUE(compiled.semanticallyValid) << src;
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
    mov rax, 0
    mov rdx, 7
    push rdx
    push rax
    call my_external
    add rsp, 16
    mov QWORD PTR [rbp - 16], rax
    mov QWORD PTR [rbp - 8], rdx
    mov rax, 0
    mov rdx, 0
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
  EXPECT_EQ(compiled.assembly, expected);
}

TEST(X86ExternTests, DefinedFunctionStillEmitsBodyAndCall) {
  const std::string src = R"(
    function int add(int a, int b) { return a + b; }
    return add(20, 22);
  )";
  const auto compiled = compileSource(src);
  ASSERT_TRUE(compiled.semanticallyValid) << src;
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
    mov rax, 0
    mov rdx, 22
    push rdx
    push rax
    mov rax, 0
    mov rdx, 20
    push rdx
    push rax
    call zara_fn_add
    add rsp, 32
    mov QWORD PTR [rbp - 16], rax
    mov QWORD PTR [rbp - 8], rdx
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
zara_fn_add:
    push rbp
    mov rbp, rsp
    sub rsp, 48
    mov QWORD PTR [rbp - 16], 0
    mov QWORD PTR [rbp - 8], 0
    mov QWORD PTR [rbp - 32], 0
    mov QWORD PTR [rbp - 24], 0
    mov QWORD PTR [rbp - 48], 0
    mov QWORD PTR [rbp - 40], 0
    mov rax, QWORD PTR [rbp + 16]
    mov rdx, QWORD PTR [rbp + 24]
    mov QWORD PTR [rbp - 16], rax
    mov QWORD PTR [rbp - 8], rdx
    mov rax, QWORD PTR [rbp + 32]
    mov rdx, QWORD PTR [rbp + 40]
    mov QWORD PTR [rbp - 32], rax
    mov QWORD PTR [rbp - 24], rdx
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov r8, QWORD PTR [rbp - 32]
    mov r9, QWORD PTR [rbp - 24]
    cmp rax, 1
    je .Lbin0_float
    cmp r8, 1
    je .Lbin0_float
    add rdx, r9
    mov QWORD PTR [rbp - 48], 0
    mov QWORD PTR [rbp - 40], rdx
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
    mov QWORD PTR [rbp - 48], 1
    movq QWORD PTR [rbp - 40], xmm0
.Lbin0_end:
    mov rax, QWORD PTR [rbp - 48]
    mov rdx, QWORD PTR [rbp - 40]
    mov rsp, rbp
    pop rbp
    ret
    xor eax, eax
    xor edx, edx
    mov rsp, rbp
    pop rbp
    ret
.section .note.GNU-stack,"",@progbits
)";
  EXPECT_EQ(compiled.assembly, expected);
  const auto run = assembleLinkAndRun(compiled.assembly);
  ASSERT_TRUE(run.assembled) << run.asStderr;
  ASSERT_TRUE(run.linked) << run.ldStderr;
  EXPECT_EQ(run.exitCode, 42);
}

TEST(X86ExternTests, ExternAndDefinedFunctionsTogether) {
  // extern syscall used for exit; defined function used for computation.
  const std::string src = R"(
    extern function int syscall(int number, int arg1);
    function int mul(int a, int b) { return a * b; }
    int v = mul(6, 7);
    syscall(60, v);
    return 0;
  )";
  expectExit(src, 42);
}
