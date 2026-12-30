#include "CodeGen/X86Generator.hpp"

#include <bit>
#include <cctype>
#include <cstdint>
#include <format>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string_view>
#include <vector>

namespace zara::codegen {

namespace {

using zara::sdt::IRInstruction;

constexpr int64_t kTagInt = 0;
constexpr int64_t kTagFloat = 1;
constexpr int64_t kTagBool = 2;
constexpr int64_t kTagString = 3;

// Encodes arbitrary symbol names into collision-free assembler identifiers.
// '_' -> "__", '.' -> "_d", '$' -> "_s" (alphanumeric characters unchanged).
[[nodiscard]] std::string encodeSymbol(std::string_view name) {
  std::string out;
  for (const char c : name) {
    if (std::isalnum(static_cast<unsigned char>(c))) {
      out.push_back(c);
    } else if (c == '_') {
      out += "__";
    } else if (c == '.') {
      out += "_d";
    } else if (c == '$') {
      out += "_s";
    }
  }
  return out;
}

[[nodiscard]] bool isTempName(const std::string &name) {
  if (name.size() < 2 || name.front() != 't') {
    return false;
  }
  for (std::size_t i = 1; i < name.size(); ++i) {
    if (!std::isdigit(static_cast<unsigned char>(name[i]))) {
      return false;
    }
  }
  return true;
}

[[nodiscard]] bool isNumericLiteral(const std::string &text) {
  if (text.empty()) {
    return false;
  }
  if (std::isdigit(static_cast<unsigned char>(text.front()))) {
    return true;
  }
  return text.size() > 1 && text.front() == '-' &&
         std::isdigit(static_cast<unsigned char>(text[1]));
}

[[nodiscard]] bool isStringLiteral(const std::string &text) {
  return text.size() >= 2 && text.front() == '"' && text.back() == '"';
}

[[nodiscard]] bool isFloatLiteral(const std::string &text) {
  return isNumericLiteral(text) && text.find('.') != std::string::npos;
}

[[nodiscard]] bool isOperandName(const std::string &text) {
  if (text.empty() || text == "true" || text == "false" || isNumericLiteral(text)) {
    return false;
  }
  if (isStringLiteral(text)) {
    return false;
  }
  if (text.size() >= 2 && text.front() == '{' && text.back() == '}') {
    return false;
  }
  return true;
}

[[nodiscard]] std::string imm64Reg(std::string_view reg, int64_t value) {
  if (value >= INT32_MIN && value <= INT32_MAX) {
    return std::format("mov {}, {}", reg, value);
  }
  return std::format("movabs {}, 0x{:x}", reg, static_cast<uint64_t>(value));
}

[[nodiscard]] std::string gasStringLiteral(const std::string &value) {
  std::string out = ".asciz \"";
  for (const unsigned char c : value) {
    if (c == '\\') {
      out += "\\\\";
    } else if (c == '"') {
      out += "\\\"";
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\t') {
      out += "\\t";
    } else if (c == '\r') {
      out += "\\r";
    } else if (c >= 0x20 && c <= 0x7e) {
      out.push_back(static_cast<char>(c));
    } else {
      out += std::format("\\{:03o}", static_cast<unsigned>(c));
    }
  }
  out += '"';
  return out;
}

struct SlotRef {
  std::string tagMem;
  std::string payloadMem;
};

[[nodiscard]] SlotRef frameSlot(std::size_t slotIndex) {
  const std::size_t tagOffset = 16 * (slotIndex + 1);
  const std::size_t payloadOffset = tagOffset - 8;
  return {"QWORD PTR [rbp - " + std::to_string(tagOffset) + "]",
          "QWORD PTR [rbp - " + std::to_string(payloadOffset) + "]"};
}

[[nodiscard]] SlotRef globalSlot(const std::string &name) {
  const std::string base = "zara_global_" + encodeSymbol(name);
  return {"QWORD PTR [rip + " + base + "]", "QWORD PTR [rip + " + base + " + 8]"};
}

class GeneratorImpl {
public:
  GeneratorImpl(const std::vector<IRInstruction> &code,
                const zara::semantic::SemanticContext &context,
                const zara::ast::Program *program)
      : code_(code), context_(context), program_(program) {}

  [[nodiscard]] std::string run() {
    collectGlobals();
    collectTopLevelSlots();

    cur_ = &text_;
    emitDirective(".text");
    emitDirective(".globl _start");
    emitLabel("_start");
    emit("push rbp");
    emit("mov rbp, rsp");
    emit("and rsp, -16");
    if (!topSlots_.empty()) {
      emit("sub rsp, " + std::to_string(topSlots_.size() * 16));
    }

    std::size_t depth = 0;
    for (std::size_t i = 0; i < code_.size(); ++i) {
      const IRInstruction &ins = code_[i];
      if (ins.op == "FUNC_BEGIN") {
        ++depth;
        continue;
      }
      if (ins.op == "FUNC_END") {
        if (depth > 0) {
          --depth;
        }
        continue;
      }
      if (depth == 0) {
        emitTopLevel(ins);
      }
    }

    emitExitZero();

    emitRuntimeHelpers();

    if (!stringValues_.empty() || usesDivZero_) {
      rodata_ << ".section .rodata\n";
      for (std::size_t i = 0; i < stringValues_.size(); ++i) {
        rodata_ << ".Lstr" << i << ":\n    "
                << gasStringLiteral(stringValues_[i]) << '\n';
      }
      if (usesDivZero_) {
        rodata_ << ".Lerr_div_zero:\n    "
                << gasStringLiteral("Runtime error: division by zero\n")
                << '\n';
      }
    }

    if (!globalOrder_.empty()) {
      bss_ << ".bss\n.align 16\n";
      for (const std::string &name : globalOrder_) {
        bss_ << "zara_global_" << encodeSymbol(name) << ":\n    .zero 16\n";
      }
    }

    std::ostringstream result;
    result << ".intel_syntax noprefix\n";
    result << text_.str();
    result << rodata_.str();
    result << bss_.str();
    result << ".section .note.GNU-stack,\"\",@progbits\n";
    return result.str();
  }

private:
  const std::vector<IRInstruction> &code_;
  const zara::semantic::SemanticContext &context_;
  const zara::ast::Program *program_;
  std::ostringstream text_;
  std::ostringstream rodata_;
  std::ostringstream bss_;
  std::ostringstream *cur_{&text_};

  std::map<std::string, std::size_t> slotIndex_;
  std::vector<std::string> topSlots_;
  std::set<std::string> globalNames_;
  std::vector<std::string> globalOrder_;

  std::map<std::string, std::size_t> stringIds_;
  std::vector<std::string> stringValues_;

  bool usesStrEq_{false};
  bool usesDivZero_{false};

  std::size_t binaryCounter_{0};
  std::size_t divCounter_{0};
  std::size_t unaryCounter_{0};
  std::size_t cmpCounter_{0};
  std::size_t truthyCounter_{0};
  std::size_t returnCounter_{0};

  void emit(const std::string &line) { *cur_ << "    " << line << '\n'; }

  void emitLabel(const std::string &label) { *cur_ << label << ":\n"; }

  void emitDirective(const std::string &directive) { *cur_ << directive << '\n'; }

  void emitExitZero() {
    emit("xor edi, edi");
    emit("mov eax, 60");
    emit("syscall");
  }

  void collectGlobals() {
    if (program_) {
      for (const auto &stmt : program_->statements) {
        if (stmt) {
          if (const auto *decl =
                  std::get_if<zara::ast::VarDeclStmt>(&stmt->node)) {
            globalNames_.insert(decl->name);
          }
        }
      }
    }

    std::size_t depth = 0;
    for (const IRInstruction &ins : code_) {
      if (ins.op == "FUNC_BEGIN") {
        ++depth;
        continue;
      }
      if (ins.op == "FUNC_END") {
        if (depth > 0) {
          --depth;
        }
        continue;
      }
      if (depth == 0 && ins.op == "ASSIGN" && !ins.result.empty() &&
          !isTempName(ins.result)) {
        globalNames_.insert(ins.result);
      }
    }
    globalOrder_.assign(globalNames_.begin(), globalNames_.end());
  }

  void addTopSlot(const std::string &name) {
    if (name.empty() || globalNames_.contains(name) ||
        slotIndex_.contains(name)) {
      return;
    }
    slotIndex_[name] = topSlots_.size();
    topSlots_.push_back(name);
  }

  static void forEachReadOperand(
      const IRInstruction &ins,
      const std::function<void(const std::string &)> &visit) {
    auto operand = [&](const std::string &s) {
      if (isOperandName(s)) {
        visit(s);
      }
    };
    if (ins.op == "ASSIGN" || ins.op == "PARAM" || ins.op == "IF_FALSE" ||
        ins.op == "IF_TRUE" || ins.op == "RETURN") {
      operand(ins.arg1);
    } else if (ins.op == "UNARY") {
      operand(ins.arg2);
    } else if (ins.op == "INDEX_LOAD") {
      operand(ins.arg1);
      operand(ins.arg2);
    } else if (ins.op == "INDEX_STORE" || ins.op == "MEMBER_STORE") {
      operand(ins.arg1);
      operand(ins.arg2);
      operand(ins.result);
    } else if (ins.op == "MEMBER_LOAD") {
      operand(ins.arg1);
    } else if (ins.op == "NEW_ARR") {
      operand(ins.arg2);
    } else if (ins.op != "NEW_OBJ" && ins.op != "CALL" && ins.op != "LABEL" &&
               ins.op != "GOTO" && ins.op != "FUNC_BEGIN" &&
               ins.op != "FUNC_END") {
      operand(ins.arg1);
      operand(ins.arg2);
    }
  }

  void collectTopLevelSlots() {
    std::size_t depth = 0;
    for (const IRInstruction &ins : code_) {
      if (ins.op == "FUNC_BEGIN") {
        ++depth;
        continue;
      }
      if (ins.op == "FUNC_END") {
        if (depth > 0) {
          --depth;
        }
        continue;
      }
      if (depth != 0) {
        continue;
      }
      if (!ins.result.empty() && ins.op != "LABEL" && ins.op != "GOTO" &&
          ins.op != "IF_FALSE" && ins.op != "IF_TRUE" && ins.op != "PARAM" &&
          ins.op != "RETURN") {
        addTopSlot(ins.result);
      }
      forEachReadOperand(ins, [this](const std::string &name) {
        addTopSlot(name);
      });
    }
  }

  [[nodiscard]] SlotRef slotFor(const std::string &name) const {
    if (auto it = slotIndex_.find(name); it != slotIndex_.end()) {
      return frameSlot(it->second);
    }
    return globalSlot(name);
  }

  [[nodiscard]] std::size_t internString(const std::string &value) {
    if (auto it = stringIds_.find(value); it != stringIds_.end()) {
      return it->second;
    }
    const std::size_t id = stringValues_.size();
    stringIds_[value] = id;
    stringValues_.push_back(value);
    return id;
  }

  void storeToSlot(const SlotRef &slot, const std::string &tagReg,
                   const std::string &payloadReg) {
    emit("mov " + slot.tagMem + ", " + tagReg);
    emit("mov " + slot.payloadMem + ", " + payloadReg);
  }

  void loadOperand(const std::string &operand, const std::string &tagReg,
                   const std::string &payloadReg) {
    if (operand.empty()) {
      emit("mov " + tagReg + ", " + std::to_string(kTagInt));
      emit("mov " + payloadReg + ", 0");
      return;
    }
    if (operand == "true" || operand == "false") {
      emit("mov " + tagReg + ", " + std::to_string(kTagBool));
      emit("mov " + payloadReg + ", " + (operand == "true" ? "1" : "0"));
      return;
    }
    if (isStringLiteral(operand)) {
      const std::size_t id =
          internString(operand.substr(1, operand.size() - 2));
      emit("mov " + tagReg + ", " + std::to_string(kTagString));
      emit("lea " + payloadReg + ", [rip + .Lstr" + std::to_string(id) + "]");
      return;
    }
    if (isNumericLiteral(operand)) {
      if (isFloatLiteral(operand)) {
        const double value = std::stod(operand);
        const uint64_t bits = std::bit_cast<uint64_t>(value);
        emit("mov " + tagReg + ", " + std::to_string(kTagFloat));
        emit(imm64Reg(payloadReg, static_cast<int64_t>(bits)));
      } else {
        const int64_t value = std::stoll(operand);
        emit("mov " + tagReg + ", " + std::to_string(kTagInt));
        emit(imm64Reg(payloadReg, value));
      }
      return;
    }
    const SlotRef slot = slotFor(operand);
    emit("mov " + tagReg + ", " + slot.tagMem);
    emit("mov " + payloadReg + ", " + slot.payloadMem);
  }

  // Converts (rax = tag, rdx = payload) into rdx = 0/1 truthiness.
  // Clobbers r8, xmm0, xmm1; preserves rax.
  void emitTruthy() {
    const std::string p = ".Ltruth" + std::to_string(truthyCounter_++);
    emit("cmp rax, " + std::to_string(kTagString));
    emit("jne " + p + "_not_str");
    emit("cmp BYTE PTR [rdx], 0");
    emit("setne r8b");
    emit("movzx r8, r8b");
    emit("mov rdx, r8");
    emit("jmp " + p + "_end");
    emitLabel(p + "_not_str");
    emit("cmp rax, " + std::to_string(kTagFloat));
    emit("jne " + p + "_int");
    emit("movq xmm1, rdx");
    emit("pxor xmm0, xmm0");
    emit("ucomisd xmm1, xmm0");
    emit("setne r8b");
    emit("movzx r8, r8b");
    emit("mov rdx, r8");
    emit("jmp " + p + "_end");
    emitLabel(p + "_int");
    emit("test rdx, rdx");
    emit("setne r8b");
    emit("movzx r8, r8b");
    emit("mov rdx, r8");
    emitLabel(p + "_end");
  }

  // Emits conversions from (tag in rax/rdx, rhs in r8/r9) to xmm0/xmm1.
  void emitToDoubleRegs(const std::string &p) {
    emitLabel(p + "_float");
    emit("cmp rax, " + std::to_string(kTagFloat));
    emit("jne " + p + "_lhs_int");
    emit("movq xmm0, rdx");
    emit("jmp " + p + "_lhs_ready");
    emitLabel(p + "_lhs_int");
    emit("cvtsi2sd xmm0, rdx");
    emitLabel(p + "_lhs_ready");
    emit("cmp r8, " + std::to_string(kTagFloat));
    emit("jne " + p + "_rhs_int");
    emit("movq xmm1, r9");
    emit("jmp " + p + "_rhs_ready");
    emitLabel(p + "_rhs_int");
    emit("cvtsi2sd xmm1, r9");
    emitLabel(p + "_rhs_ready");
  }

  void emitArithmetic(const IRInstruction &ins) {
    const std::size_t id = binaryCounter_++;
    const std::string p = ".Lbin" + std::to_string(id);
    const SlotRef dest = slotFor(ins.result);
    const std::string intOp = ins.op == "+" ? "add" : (ins.op == "-" ? "sub" : "imul");
    const std::string sseOp = ins.op == "+" ? "addsd" : (ins.op == "-" ? "subsd" : "mulsd");

    loadOperand(ins.arg1, "rax", "rdx");
    loadOperand(ins.arg2, "r8", "r9");
    emit("cmp rax, " + std::to_string(kTagFloat));
    emit("je " + p + "_float");
    emit("cmp r8, " + std::to_string(kTagFloat));
    emit("je " + p + "_float");

    emit(intOp + " rdx, r9");
    storeToSlot(dest, std::to_string(kTagInt), "rdx");
    emit("jmp " + p + "_end");

    emitToDoubleRegs(p);
    emit(sseOp + " xmm0, xmm1");
    emit("mov " + dest.tagMem + ", " + std::to_string(kTagFloat));
    emit("movq " + dest.payloadMem + ", xmm0");
    emitLabel(p + "_end");
  }

  void emitDiv(const IRInstruction &ins) {
    usesDivZero_ = true;
    const std::size_t id = divCounter_++;
    const std::string p = ".Ldiv" + std::to_string(id);
    const SlotRef dest = slotFor(ins.result);

    loadOperand(ins.arg1, "rax", "rdx");
    loadOperand(ins.arg2, "r8", "r9");
    emit("cmp rax, " + std::to_string(kTagFloat));
    emit("je " + p + "_float");
    emit("cmp r8, " + std::to_string(kTagFloat));
    emit("je " + p + "_float");

    emit("test r9, r9");
    emit("je " + p + "_div_zero");
    emit(imm64Reg("r10", INT64_MIN));
    emit("cmp rdx, r10");
    emit("jne " + p + "_do_idiv");
    emit("cmp r9, -1");
    emit("jne " + p + "_do_idiv");
    emit("mov rdx, r10");
    emit("jmp " + p + "_store_int");
    emitLabel(p + "_do_idiv");
    emit("mov rax, rdx");
    emit("cqo");
    emit("idiv r9");
    emit("mov rdx, rax");
    emitLabel(p + "_store_int");
    storeToSlot(dest, std::to_string(kTagInt), "rdx");
    emit("jmp " + p + "_end");

    emitToDoubleRegs(p);
    emit("pxor xmm2, xmm2");
    emit("ucomisd xmm1, xmm2");
    emit("je " + p + "_div_zero");
    emit("divsd xmm0, xmm1");
    emit("mov " + dest.tagMem + ", " + std::to_string(kTagFloat));
    emit("movq " + dest.payloadMem + ", xmm0");
    emit("jmp " + p + "_end");

    emitLabel(p + "_div_zero");
    emit("lea rdi, [rip + .Lerr_div_zero]");
    emit("jmp __zara_error_exit");
    emitLabel(p + "_end");
  }

  void emitUnary(const IRInstruction &ins) {
    const SlotRef dest = slotFor(ins.result);
    if (ins.arg1 == "+") {
      loadOperand(ins.arg2, "rax", "rdx");
      storeToSlot(dest, "rax", "rdx");
      return;
    }
    if (ins.arg1 == "-") {
      const std::string p = ".Lun" + std::to_string(unaryCounter_++);
      loadOperand(ins.arg2, "rax", "rdx");
      emit("cmp rax, " + std::to_string(kTagFloat));
      emit("jne " + p + "_int");
      emit(imm64Reg("r8", INT64_MIN));
      emit("xor rdx, r8");
      storeToSlot(dest, "rax", "rdx");
      emit("jmp " + p + "_end");
      emitLabel(p + "_int");
      emit("neg rdx");
      storeToSlot(dest, std::to_string(kTagInt), "rdx");
      emitLabel(p + "_end");
      return;
    }
    if (ins.arg1 == "!") {
      loadOperand(ins.arg2, "rax", "rdx");
      emitTruthy();
      emit("xor rdx, 1");
      storeToSlot(dest, std::to_string(kTagBool), "rdx");
      return;
    }
  }

  void emitLogical(const IRInstruction &ins) {
    const SlotRef dest = slotFor(ins.result);
    loadOperand(ins.arg1, "rax", "rdx");
    emitTruthy();
    emit("mov r10, rdx");
    loadOperand(ins.arg2, "rax", "rdx");
    emitTruthy();
    emit(std::string(ins.op == "&&" ? "and" : "or") + " rdx, r10");
    storeToSlot(dest, std::to_string(kTagBool), "rdx");
  }

  void emitComparison(const IRInstruction &ins) {
    const std::size_t id = cmpCounter_++;
    const std::string p = ".Lcmp" + std::to_string(id);
    const SlotRef dest = slotFor(ins.result);
    const std::string &op = ins.op;

    std::string intCc;
    std::string floatCc;
    if (op == "<") {
      intCc = "l";
      floatCc = "b";
    } else if (op == "<=") {
      intCc = "le";
      floatCc = "be";
    } else if (op == ">") {
      intCc = "g";
      floatCc = "a";
    } else if (op == ">=") {
      intCc = "ge";
      floatCc = "ae";
    } else if (op == "==") {
      intCc = "e";
      floatCc = "e";
    } else {
      intCc = "ne";
      floatCc = "ne";
    }

    const bool isEquality = (op == "==" || op == "!=");
    loadOperand(ins.arg1, "rax", "rdx");
    loadOperand(ins.arg2, "r8", "r9");

    if (isEquality) {
      usesStrEq_ = true;
      emit("cmp rax, " + std::to_string(kTagString));
      emit("jne " + p + "_num");
      emit("cmp r8, " + std::to_string(kTagString));
      emit("jne " + p + "_num");
      emit("mov rdi, rdx");
      emit("mov rsi, r9");
      emit("call __zara_str_eq");
      emit("movzx edx, al");
      if (op == "!=") {
        emit("xor rdx, 1");
      }
      emit("jmp " + p + "_store");
      emitLabel(p + "_num");
    }

    emit("cmp rax, " + std::to_string(kTagFloat));
    emit("je " + p + "_float");
    emit("cmp r8, " + std::to_string(kTagFloat));
    emit("je " + p + "_float");
    emit("cmp rdx, r9");
    emit("set" + intCc + " al");
    emit("movzx edx, al");
    emit("jmp " + p + "_store");

    emitToDoubleRegs(p);
    emit("ucomisd xmm0, xmm1");
    emit("set" + floatCc + " al");
    emit("movzx edx, al");

    emitLabel(p + "_store");
    storeToSlot(dest, std::to_string(kTagBool), "rdx");
  }

  void emitTopReturn(const IRInstruction &ins) {
    const std::size_t id = returnCounter_++;
    const std::string p = ".Lret" + std::to_string(id);
    if (ins.arg1.empty()) {
      emit("xor edi, edi");
    } else {
      loadOperand(ins.arg1, "rax", "rdx");
      emit("cmp rax, " + std::to_string(kTagFloat));
      emit("jne " + p + "_int");
      emit("movq xmm0, rdx");
      emit("cvttsd2si rdi, xmm0");
      emit("jmp " + p + "_exit");
      emitLabel(p + "_int");
      emit("mov rdi, rdx");
      emitLabel(p + "_exit");
    }
    emit("mov eax, 60");
    emit("syscall");
  }

  void emitRuntimeHelpers() {
    if (usesStrEq_) {
      emitLabel("__zara_str_eq");
      emit("xor eax, eax");
      emitLabel(".Lstr_eq_loop");
      emit("mov cl, BYTE PTR [rdi]");
      emit("cmp cl, BYTE PTR [rsi]");
      emit("jne .Lstr_eq_ne");
      emit("test cl, cl");
      emit("je .Lstr_eq_eq");
      emit("inc rdi");
      emit("inc rsi");
      emit("jmp .Lstr_eq_loop");
      emitLabel(".Lstr_eq_eq");
      emit("mov eax, 1");
      emit("ret");
      emitLabel(".Lstr_eq_ne");
      emit("xor eax, eax");
      emit("ret");
    }
    if (usesDivZero_) {
      emitLabel("__zara_error_exit");
      emit("mov rsi, rdi");
      emit("xor edx, edx");
      emitLabel(".Lerr_strlen_loop");
      emit("cmp BYTE PTR [rsi + rdx], 0");
      emit("je .Lerr_strlen_done");
      emit("inc rdx");
      emit("jmp .Lerr_strlen_loop");
      emitLabel(".Lerr_strlen_done");
      emit("mov eax, 1");
      emit("mov edi, 2");
      emit("syscall");
      emit("mov edi, 1");
      emit("mov eax, 60");
      emit("syscall");
    }
  }

  static std::string tacLabelAsm(const std::string &name) {
    return ".L" + name;
  }

  void emitBranchIf(const IRInstruction &ins, bool jumpOnTrue) {
    loadOperand(ins.arg1, "rax", "rdx");
    emitTruthy();
    emit("test rdx, rdx");
    emit(std::string(jumpOnTrue ? "jne " : "je ") + tacLabelAsm(ins.result));
  }

  // Lowers straight-line and branch instructions shared by _start and functions.
  void emitInstruction(const IRInstruction &ins) {
    if (ins.op == "ASSIGN") {
      const SlotRef dest = slotFor(ins.result);
      loadOperand(ins.arg1, "rax", "rdx");
      storeToSlot(dest, "rax", "rdx");
    } else if (ins.op == "+" || ins.op == "-" || ins.op == "*") {
      emitArithmetic(ins);
    } else if (ins.op == "/") {
      emitDiv(ins);
    } else if (ins.op == "UNARY") {
      emitUnary(ins);
    } else if (ins.op == "&&" || ins.op == "||") {
      emitLogical(ins);
    } else if (ins.op == "<" || ins.op == "<=" || ins.op == ">" ||
               ins.op == ">=" || ins.op == "==" || ins.op == "!=") {
      emitComparison(ins);
    } else if (ins.op == "LABEL") {
      emitLabel(tacLabelAsm(ins.result));
    } else if (ins.op == "GOTO") {
      emit("jmp " + tacLabelAsm(ins.result));
    } else if (ins.op == "IF_FALSE") {
      emitBranchIf(ins, false);
    } else if (ins.op == "IF_TRUE") {
      emitBranchIf(ins, true);
    }
    (void)context_;
  }

  void emitTopLevel(const IRInstruction &ins) {
    if (ins.op == "RETURN") {
      emitTopReturn(ins);
      return;
    }
    emitInstruction(ins);
  }
};

} // namespace

std::string X86Generator::generate(
    const std::vector<zara::sdt::IRInstruction> &code,
    const zara::semantic::SemanticContext &context,
    const zara::ast::Program *program) {
  return GeneratorImpl(code, context, program).run();
}

} // namespace zara::codegen
