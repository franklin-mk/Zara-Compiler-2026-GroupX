#ifndef CODEGEN_X86_GENERATOR_HPP
#define CODEGEN_X86_GENERATOR_HPP

#include <string>
#include <vector>

#include "Analyzer/SemanticContext.hpp"
#include "Parser/AST.hpp"
#include "SDT/SDTAttributes.hpp"

namespace zara::codegen {

// Lowers Zara TAC to standalone x86-64 assembly (GNU as, Intel syntax) using
// only baseline nocona instructions (SSE2 included, no later ISA extensions).
//
// Every value occupies a 16-byte tagged slot: tag qword at offset 0 and payload
// qword at offset 8. Tags are:
//   0 = int (int64 payload), 1 = float (IEEE-754 double bits),
//   2 = bool (0/1 payload), 3 = string (NUL-terminated char* payload),
//   4 = array/stack (pointer to {length, capacity, data} header),
//   5 = object (pointer to {vtable*, 16-byte field slots...}).
class X86Generator {
public:
  // `context` supplies class layouts, inheritance links, and overloads.
  // `program` (optional) supplies local variable declarations and return types
  // to refine static field lookup; generation is deterministic either way.
  [[nodiscard]] static std::string
  generate(const std::vector<zara::sdt::IRInstruction> &code,
           const zara::semantic::SemanticContext &context,
           const zara::ast::Program *program = nullptr);
};

} // namespace zara::codegen

#endif // CODEGEN_X86_GENERATOR_HPP
