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

} // namespace

TEST(X86ArithmeticTests, SubtractionExactAssemblyAndExecution) {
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
    mov r8, 0
    mov r9, 3
    cmp rax, 1
    je .Lbin0_float
    cmp r8, 1
    je .Lbin0_float
    sub rdx, r9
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
    subsd xmm0, xmm1
    mov QWORD PTR [rbp - 16], 1
    movq QWORD PTR [rbp - 8], xmm0
.Lbin0_end:
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov QWORD PTR [rip + zara_global_a], rax
    mov QWORD PTR [rip + zara_global_a + 8], rdx
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_a:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExact("int a = 10 - 3;", expected);
  expectExit("int a = 10 - 3;", 0);
  expectExit("int a = 50; int b = a - 8; int c = b * 3; return c;", 126);
  expectExit("return 2 + 3 * 4 - 10 / 2;", 9);
  expectExit("float f = 7.5 - 2.25; f = f * 2.0; int r = 10; return r;", 10);
}

TEST(X86ArithmeticTests, DivisionExactAssemblyAndExecution) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
    mov rax, 0
    mov rdx, 20
    mov r8, 0
    mov r9, 5
    cmp rax, 1
    je .Ldiv0_float
    cmp r8, 1
    je .Ldiv0_float
    test r9, r9
    je .Ldiv0_div_zero
    movabs r10, 0x8000000000000000
    cmp rdx, r10
    jne .Ldiv0_do_idiv
    cmp r9, -1
    jne .Ldiv0_do_idiv
    mov rdx, r10
    jmp .Ldiv0_store_int
.Ldiv0_do_idiv:
    mov rax, rdx
    cqo
    idiv r9
    mov rdx, rax
.Ldiv0_store_int:
    mov QWORD PTR [rbp - 16], 0
    mov QWORD PTR [rbp - 8], rdx
    jmp .Ldiv0_end
.Ldiv0_float:
    cmp rax, 1
    jne .Ldiv0_lhs_int
    movq xmm0, rdx
    jmp .Ldiv0_lhs_ready
.Ldiv0_lhs_int:
    cvtsi2sd xmm0, rdx
.Ldiv0_lhs_ready:
    cmp r8, 1
    jne .Ldiv0_rhs_int
    movq xmm1, r9
    jmp .Ldiv0_rhs_ready
.Ldiv0_rhs_int:
    cvtsi2sd xmm1, r9
.Ldiv0_rhs_ready:
    pxor xmm2, xmm2
    ucomisd xmm1, xmm2
    je .Ldiv0_div_zero
    divsd xmm0, xmm1
    mov QWORD PTR [rbp - 16], 1
    movq QWORD PTR [rbp - 8], xmm0
    jmp .Ldiv0_end
.Ldiv0_div_zero:
    lea rdi, [rip + .Lerr_div_zero]
    jmp __zara_error_exit
.Ldiv0_end:
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov QWORD PTR [rip + zara_global_c], rax
    mov QWORD PTR [rip + zara_global_c + 8], rdx
    xor edi, edi
    mov eax, 60
    syscall
__zara_error_exit:
    mov rsi, rdi
    xor edx, edx
.Lerr_strlen_loop:
    cmp BYTE PTR [rsi + rdx], 0
    je .Lerr_strlen_done
    inc rdx
    jmp .Lerr_strlen_loop
.Lerr_strlen_done:
    mov eax, 1
    mov edi, 2
    syscall
    mov edi, 1
    mov eax, 60
    syscall
.section .rodata
.Lerr_div_zero:
    .asciz "Runtime error: division by zero\n"
.bss
.align 16
zara_global_c:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExact("int c = 20 / 5;", expected);
  expectExit("return 84 / 2;", 42);
  expectExit("return (0 - 20) / 3;", 250); // -6 truncated toward zero, mod 256
  expectExit("float x = 7.5 / 2.5; int r = 3; return r;", 3);
  expectExit("float x = 7 / 2.0; int r = 3; return r;", 3);
  expectExit("return 10 / 0;", 1, "Runtime error: division by zero\n");
  expectExit("float z = 0.0; float bad = 1.5 / z; return 0;", 1,
             "Runtime error: division by zero\n");
}

TEST(X86ArithmeticTests, UnaryMinusExactAssembly) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
    mov rax, 0
    mov rdx, 5
    cmp rax, 1
    jne .Lun0_int
    movabs r8, 0x8000000000000000
    xor rdx, r8
    mov QWORD PTR [rbp - 16], rax
    mov QWORD PTR [rbp - 8], rdx
    jmp .Lun0_end
.Lun0_int:
    neg rdx
    mov QWORD PTR [rbp - 16], 0
    mov QWORD PTR [rbp - 8], rdx
.Lun0_end:
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov QWORD PTR [rip + zara_global_a], rax
    mov QWORD PTR [rip + zara_global_a + 8], rdx
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_a:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExact("int a = -5;", expected);
}

TEST(X86ArithmeticTests, UnaryNotExactAssembly) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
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
    xor rdx, 1
    mov QWORD PTR [rbp - 16], 2
    mov QWORD PTR [rbp - 8], rdx
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov QWORD PTR [rip + zara_global_b], rax
    mov QWORD PTR [rip + zara_global_b + 8], rdx
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_b:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExact("bool b = !true;", expected);
}

TEST(X86ArithmeticTests, UnaryOperatorsExecution) {
  expectExit("int a = -5; return a;", 251); // -5 mod 256
  expectExit("int a = -5; int b = -a; return b;", 5);
  expectExit("int a = +7; return +a;", 7);
  expectExit("float f = -1.5; float g = -f; int r = 1; return r;", 1);
  expectExit("float f = 2.5; float g = -f; int r = 0; if (g < 0.0) { r = 254; } return r;", 254); // -2.5 truncated behavior observed via condition
  expectExit("bool b = !false; if (b) { return 1; } return 0;", 1);
  expectExit("bool b = !true; if (b) { return 1; } return 0;", 0);
  expectExit("bool b = !0; if (b) { return 1; } return 0;", 1);
  expectExit("bool b = !42; if (b) { return 1; } return 0;", 0);
  expectExit("bool b = !0.0; if (b) { return 1; } return 0;", 1);
  expectExit("bool b = !2.5; if (b) { return 1; } return 0;", 0);
  expectExit("bool b = !!7; if (b) { return 1; } return 0;", 1);
}

TEST(X86ArithmeticTests, ComparisonLessThanExactAssembly) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
    mov rax, 0
    mov rdx, 3
    mov r8, 0
    mov r9, 4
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
    mov QWORD PTR [rip + zara_global_b], rax
    mov QWORD PTR [rip + zara_global_b + 8], rdx
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_b:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExact("bool b = 3 < 4;", expected);
}

TEST(X86ArithmeticTests, NumericAndBoolComparisonsExecution) {
  const struct {
    const char *expr;
    int expected;
  } cases[] = {
      {"3 < 4", 1},       {"4 < 4", 0},       {"3 <= 3", 1},
      {"3 <= 2", 0},      {"5 > 2", 1},       {"2 > 5", 0},
      {"5 >= 5", 1},      {"4 >= 5", 0},      {"1 == 1", 1},
      {"1 == 2", 0},      {"1 != 2", 1},      {"1 != 1", 0},
      {"true == true", 1}, {"true == false", 0}, {"true != false", 1},
      {"1.5 < 2.0", 1},   {"2.5 >= 2.5", 1},  {"2 < 2.5", 1},
      {"3 > 2.5", 1},     {"2.0 == 2", 1},    {"2.0 != 2.5", 1},
  };
  for (const auto &c : cases) {
    SCOPED_TRACE(c.expr);
    expectExit(std::string("int r = 0; if (") + c.expr + ") { r = 1; } return r;", c.expected);
  }
  expectExit("int a = -5; int r = 0; if (a < 2) { r = 1; } return r;", 1); // signed int compare, not unsigned
  expectExit("int a = -5; int b = -2; int r = 0; if (a < b) { r = 1; } return r;", 1);
  expectExit("int a = -5; int b = -2; int r = 0; if (a > b) { r = 1; } return r;", 0);
}

TEST(X86ArithmeticTests, LogicalAndExactAssembly) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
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
    mov r10, rdx
    mov rax, 2
    mov rdx, 0
    cmp rax, 3
    jne .Ltruth1_not_str
    cmp BYTE PTR [rdx], 0
    setne r8b
    movzx r8, r8b
    mov rdx, r8
    jmp .Ltruth1_end
.Ltruth1_not_str:
    cmp rax, 1
    jne .Ltruth1_int
    movq xmm1, rdx
    pxor xmm0, xmm0
    ucomisd xmm1, xmm0
    setne r8b
    movzx r8, r8b
    mov rdx, r8
    jmp .Ltruth1_end
.Ltruth1_int:
    test rdx, rdx
    setne r8b
    movzx r8, r8b
    mov rdx, r8
.Ltruth1_end:
    and rdx, r10
    mov QWORD PTR [rbp - 16], 2
    mov QWORD PTR [rbp - 8], rdx
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov QWORD PTR [rip + zara_global_b], rax
    mov QWORD PTR [rip + zara_global_b + 8], rdx
    xor edi, edi
    mov eax, 60
    syscall
.bss
.align 16
zara_global_b:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExact("bool b = true && false;", expected);
}

TEST(X86ArithmeticTests, LogicalExecution) {
  expectExit("bool b = true && true; if (b) { return 1; } return 0;", 1);
  expectExit("bool b = true && false; if (b) { return 1; } return 0;", 0);
  expectExit("bool b = false || true; if (b) { return 1; } return 0;", 1);
  expectExit("bool b = false || false; if (b) { return 1; } return 0;", 0);
  expectExit("int r = 0; if (1 && 2) { r = 1; } return r;", 1);
  expectExit("int r = 0; if (0 || 5) { r = 1; } return r;", 1);
  expectExit("bool a = true && false || true; int r = 0; if (a) { r = 1; } return r;", 1);
  expectExit("bool a = !(3 < 4); int r = 0; if (a) { r = 1; } return r;", 0);
  expectExit("bool a = !(3 > 4) && (2 == 2); int r = 0; if (a) { r = 1; } return r;", 1);
}

TEST(X86ArithmeticTests, StringLiteralAndEqualityExactAssembly) {
  const std::string expected = R"(.intel_syntax noprefix
.text
.globl _start
_start:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 16
    mov rax, 3
    lea rdx, [rip + .Lstr0]
    mov QWORD PTR [rip + zara_global_s], rax
    mov QWORD PTR [rip + zara_global_s + 8], rdx
    mov rax, QWORD PTR [rip + zara_global_s]
    mov rdx, QWORD PTR [rip + zara_global_s + 8]
    mov r8, 3
    lea r9, [rip + .Lstr0]
    cmp rax, 3
    jne .Lcmp0_num
    cmp r8, 3
    jne .Lcmp0_num
    mov rdi, rdx
    mov rsi, r9
    call __zara_str_eq
    movzx edx, al
    jmp .Lcmp0_store
.Lcmp0_num:
    cmp rax, 1
    je .Lcmp0_float
    cmp r8, 1
    je .Lcmp0_float
    cmp rdx, r9
    sete al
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
    sete al
    movzx edx, al
.Lcmp0_store:
    mov QWORD PTR [rbp - 16], 2
    mov QWORD PTR [rbp - 8], rdx
    mov rax, QWORD PTR [rbp - 16]
    mov rdx, QWORD PTR [rbp - 8]
    mov QWORD PTR [rip + zara_global_b], rax
    mov QWORD PTR [rip + zara_global_b + 8], rdx
    xor edi, edi
    mov eax, 60
    syscall
__zara_str_eq:
    xor eax, eax
.Lstr_eq_loop:
    mov cl, BYTE PTR [rdi]
    cmp cl, BYTE PTR [rsi]
    jne .Lstr_eq_ne
    test cl, cl
    je .Lstr_eq_eq
    inc rdi
    inc rsi
    jmp .Lstr_eq_loop
.Lstr_eq_eq:
    mov eax, 1
    ret
.Lstr_eq_ne:
    xor eax, eax
    ret
.section .rodata
.Lstr0:
    .asciz "hi"
.bss
.align 16
zara_global_b:
    .zero 16
zara_global_s:
    .zero 16
.section .note.GNU-stack,"",@progbits
)";
  expectExact("string s = \"hi\"; bool b = s == \"hi\";", expected);
}

TEST(X86ArithmeticTests, StringEqualityAndEscapesExecution) {
  expectExit("int r = 0; if (\"abc\" == \"abc\") { r = 1; } return r;", 1);
  expectExit("int r = 0; if (\"abc\" == \"abd\") { r = 1; } return r;", 0);
  expectExit("int r = 0; if (\"abc\" != \"abd\") { r = 1; } return r;", 1);
  expectExit("int r = 0; if (\"abc\" != \"abc\") { r = 1; } return r;", 0);
  expectExit("int r = 0; if (\"\" == \"\") { r = 1; } return r;", 1);
  expectExit("int r = 0; if (\"\" == \"x\") { r = 1; } return r;", 0);
  expectExit("string a = \"hello\"; string b = a; int r = 0; if (a == b) { r = 1; } return r;", 1);
  expectExit("string a = \"a\\\"b\\\\c\\n\\t\\r\"; int r = 0; if (a == \"a\\\"b\\\\c\\n\\t\\r\") { r = 1; } return r;", 1);
  expectExit("string a = \"a\\nb\"; string b = \"a b\"; int r = 0; if (a != b) { r = 1; } return r;", 1);
}
