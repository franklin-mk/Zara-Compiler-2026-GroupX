#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "NativeTestHelpers.hpp"

namespace {

using zara_test::native::assembleLinkAndRun;
using zara_test::native::compileSource;

void expectExact(std::string_view source, const std::string &expected) {
  const auto compiled = compileSource(source);
  ASSERT_TRUE(compiled.semanticallyValid) << source;
  EXPECT_EQ(compiled.assembly, expected);
}

void expectExit(std::string_view source, int expectedExit,
                bool optimize = false) {
  const auto compiled = compileSource(source, optimize);
  ASSERT_TRUE(compiled.semanticallyValid) << source;
  const auto run = assembleLinkAndRun(compiled.assembly);
  EXPECT_TRUE(run.assembled) << run.asStderr << "\nAssembly:\n"
                            << compiled.assembly;
  ASSERT_TRUE(run.linked) << run.ldStderr;
  EXPECT_EQ(run.exitCode, expectedExit) << "source: " << source;
}

} // namespace

TEST(X86ControlFlowTests, IfWithoutElseExactAssembly) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
    mov rax, 0
    mov rdx, 0
    mov QWORD PTR [rip + zara_global_x], rax
    mov QWORD PTR [rip + zara_global_x + 8], rdx
    mov rax, 0
    mov rdx, 1
    mov r8, 0
    mov r9, 2
    cmp rax, 1
    je .Lcmp0_float
    cmp r8, 1
    je .Lcmp0_float
    cmp rdx, r9
    setl al
    movzx edx, al
    jmp .Lcmp0_store
.Lcmp0_float:
    cmp rax, 1
    jne .Lcmp0_lhs_int
    movq xmm0, rdx
    jmp .Lcmp0_lhs_ready
.Lcmp0_lhs_int:
    cvtsi2sd xmm0, rdx
.Lcmp0_lhs_ready:
    cmp r8, 1
    jne .Lcmp0_rhs_int
    movq xmm1, r9
    jmp .Lcmp0_rhs_ready
.Lcmp0_rhs_int:
    cvtsi2sd xmm1, r9
.Lcmp0_rhs_ready:
    ucomisd xmm0, xmm1
    setb al
    movzx edx, al
.Lcmp0_store:
    mov QWORD PTR [rbp - 16], 2
    mov QWORD PTR [rbp - 8], rdx
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    cmp rax, 3
    jne .Ltruth0_not_str
    cmp BYTE PTR [rdx], 0
    setne r8b
    movzx r8, r8b
    mov rdx, r8
    jmp .Ltruth0_end
.Ltruth0_not_str:
    cmp rax, 1
    jne .Ltruth0_int
    movq xmm1, rdx
    pxor xmm0, xmm0
    ucomisd xmm1, xmm0
    setne r8b
    movzx r8, r8b
    mov rdx, r8
    jmp .Ltruth0_end
.Ltruth0_int:
    test rdx, rdx
    setne r8b
    movzx r8, r8b
    mov rdx, r8
.Ltruth0_end:
    test rdx, rdx
    je .LL_end_1
    mov rax, 0
    mov rdx, 5
    mov QWORD PTR [rip + zara_global_x], rax
    mov QWORD PTR [rip + zara_global_x + 8], rdx
.LL_end_1:
    mov rax, QWORD PTR [rip + zara_global_x]
    mov rdx, QWORD PTR [rip + zara_global_x + 8]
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
zara_global_x:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExact("int x = 0; if (1 < 2) { x = 5; } return x;", expected);
}

TEST(X86ControlFlowTests, IfFalseAndLabelExactAssemblyWithoutTemps) {
  // `if (true) {}` emits only `IF_FALSE true, L_end_1` and `LABEL L_end_1`,
  // so no stack temporaries or sub rsp adjustment are needed.
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    mov rax, 2
    mov rdx, 1
    cmp rax, 3
    jne .Ltruth0_not_str
    cmp BYTE PTR [rdx], 0
    setne r8b
    movzx r8, r8b
    mov rdx, r8
    jmp .Ltruth0_end
.Ltruth0_not_str:
    cmp rax, 1
    jne .Ltruth0_int
    movq xmm1, rdx
    pxor xmm0, xmm0
    ucomisd xmm1, xmm0
    setne r8b
    movzx r8, r8b
    mov rdx, r8
    jmp .Ltruth0_end
.Ltruth0_int:
    test rdx, rdx
    setne r8b
    movzx r8, r8b
    mov rdx, r8
.Ltruth0_end:
    test rdx, rdx
    je .LL_end_1
.LL_end_1:
    xor edi, edi
    mov eax, 60
    syscall
.section .note.GNU-stack,"",@progbits
)";
  expectExact("if (true) {}", expected);
  expectExit("if (true) {}", 0);
}

TEST(X86ControlFlowTests, IfElseBranchesAndEarlyReturns) {
  expectExit("int x = 0; if (x == 0) { x = 3; } else { x = 9; } return x;", 3);
  expectExit("int x = 1; if (x == 0) { x = 3; } else { x = 9; } return x;", 9);
  expectExit("int x = 0; if (1 < 0) x = 5; return x;", 0);
  expectExit("int x = 4; if (x > 2) { if (x < 10) { return 7; } } return 1;", 7);
  expectExit("if (false) return 1; else return 2;", 2);
  expectExit(
      "int a = 5; int b = 12; int c = 0;"
      "if (a > 3 && b > 10) { c = 1; } else { c = 2; } return c;",
      1);
  expectExit(
      "int n = 7; int kind = 0;"
      "if (n < 0) kind = 1; else if (n == 0) kind = 2; else kind = 3;"
      "return kind;",
      3);
}

TEST(X86ControlFlowTests, WhileLoopsAndNestedLoops) {
  expectExit(
      "int i = 0; int s = 0; while (i < 5) { s = s + i; i = i + 1; } return s;",
      10);
  expectExit("int i = 0; while (i < 10) i = i + 3; return i;", 12);
  expectExit("int i = 0; while (false) i = i + 1; return i + 7;", 7);
  // Factorial 5! = 120
  expectExit(
      "int n = 5; int fact = 1; while (n > 1) { fact = fact * n; n = n - 1; }"
      "return fact;",
      120);
  // Nested loops: count pairs (i, j) with 0 <= i < 5, 0 <= j < i -> 10 pairs.
  expectExit(
      "int count = 0; int i = 0;"
      "while (i < 5) { int j = 0; while (j < i) { count = count + 1; j = j + 1; }"
      " i = i + 1; } return count;",
      10);
  // Return from inside a loop exits the program immediately.
  expectExit(
      "int i = 0; while (i < 100) { if (i == 6) { return i; } i = i + 1; }"
      "return -1;",
      6);
}

TEST(X86ControlFlowTests, DoWhileAndForLoops) {
  expectExit("int i = 0; do { i = i + 1; } while (i < 3); return i;", 3);
  expectExit("int i = 0; do { i = i + 5; } while (i < 3); return i;", 5);
  expectExit("int s = 0; for (int i = 0; i < 4; i = i + 1) { s = s + i; } return s;",
             6);
  expectExit("int s = 0; for (int i = 0; i < 10; i = i + 1) s = s + 2; return s;",
             20);
  // Inner `i` declared in for-init is in scope after loop in flat frame.
  expectExit("int total = 0; for (int i = 0; i < 3; i = i + 1) { total = total + i * i; } return total;",
             5);
  expectExit(
      "int s = 0; for (int i = 0; i < 3; i = i + 1) {"
      "  for (int j = 0; j < 3; j = j + 1) { s = s + 1; }"
      "} return s;",
      9);
}

TEST(X86ControlFlowTests, LoopConditionsUsingFloatsStringsAndUnaryNot) {
  expectExit("float f = 0.5; int n = 0; while (f < 4.0) { f = f + 0.5; n = n + 1; } return n;",
             7);
  expectExit("string s = \"ab\"; int n = 0; while (s == \"ab\" && n < 4) { n = n + 1; } return n;",
             4);
  expectExit("int i = 0; while (!(i >= 3)) { i = i + 1; } return i;", 3);
}

TEST(X86ControlFlowTests, OptimizedControlFlowMatchesUnoptimized) {
  const std::string src =
      "int s = 0; for (int i = 0; i < 6; i = i + 1) { if (i > 2) { s = s + i; } }"
      " return s;";
  expectExit(src, 12, false);
  expectExit(src, 12, true);
}
