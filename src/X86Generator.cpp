#include "CodeGen/X86Generator.hpp"

#include <bit>
#include <cctype>
#include <cstdint>
#include <format>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace zara::codegen {

namespace {

using zara::sdt::IRInstruction;

constexpr int64_t kTagInt = 0;
constexpr int64_t kTagFloat = 1;
constexpr int64_t kTagBool = 2;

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

[[nodiscard]] bool isFloatLiteral(const std::string &text) {
  return isNumericLiteral(text) && text.find('.') != std::string::npos;
}

[[nodiscard]] bool isOperandName(const std::string &text) {
  if (text.empty() || text == "true" || text == "false" || isNumericLiteral(text)) {
    return false;
  }
  if (text.size() >= 2 &&
      ((text.front() == '"' && text.back() == '"') ||
       (text.front() == '{' && text.back() == '}'))) {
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
  return {"QWORD PTR [rip + " + base + "]",
          "QWORD PTR [rip + " + base + " + 8]"};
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

    // Fallthrough exit (status 0) when top-level execution reaches the end.
    emit("xor edi, edi");
    emit("mov eax, 60");
    emit("syscall");

    if (!globalOrder_.empty()) {
      bss_ << ".bss\n.align 16\n";
      for (const std::string &name : globalOrder_) {
        bss_ << "zara_global_" << encodeSymbol(name) << ":\n    .zero 16\n";
      }
    }

    std::ostringstream result;
    result << ".intel_syntax noprefix\n";
    result << text_.str();
    if (!bss_.str().empty()) {
      result << bss_.str();
    }
    result << ".section .note.GNU-stack,\"\",@progbits\n";
    return result.str();
  }

private:
  const std::vector<IRInstruction> &code_;
  const zara::semantic::SemanticContext &context_;
  const zara::ast::Program *program_;
  std::ostringstream text_;
  std::ostringstream bss_;
  std::ostringstream *cur_{&text_};

  std::map<std::string, std::size_t> slotIndex_;
  std::vector<std::string> topSlots_;
  std::set<std::string> globalNames_;
  std::vector<std::string> globalOrder_;
  std::size_t binaryCounter_{0};
  std::size_t returnCounter_{0};

  void emit(const std::string &line) { *cur_ << "    " << line << '\n'; }

  void emitLabel(const std::string &label) { *cur_ << label << ":\n"; }

  void emitDirective(const std::string &directive) {
    *cur_ << directive << '\n';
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

  void emitAdd(const IRInstruction &ins) {
    const std::size_t id = binaryCounter_++;
    const std::string p = ".Lbin" + std::to_string(id);
    const SlotRef dest = slotFor(ins.result);

    loadOperand(ins.arg1, "rax", "rdx");
    loadOperand(ins.arg2, "r8", "r9");
    emit("cmp rax, " + std::to_string(kTagFloat));
    emit("je " + p + "_float");
    emit("cmp r8, " + std::to_string(kTagFloat));
    emit("je " + p + "_float");

    emit("add rdx, r9");
    storeToSlot(dest, std::to_string(kTagInt), "rdx");
    emit("jmp " + p + "_end");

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
    emit("addsd xmm0, xmm1");
    emit("mov " + dest.tagMem + ", " + std::to_string(kTagFloat));
    emit("movq " + dest.payloadMem + ", xmm0");
    emitLabel(p + "_end");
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

  void emitTopLevel(const IRInstruction &ins) {
    if (ins.op == "ASSIGN") {
      const SlotRef dest = slotFor(ins.result);
      loadOperand(ins.arg1, "rax", "rdx");
      storeToSlot(dest, "rax", "rdx");
    } else if (ins.op == "+") {
      emitAdd(ins);
    } else if (ins.op == "RETURN") {
      emitTopReturn(ins);
    }
    (void)context_;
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
