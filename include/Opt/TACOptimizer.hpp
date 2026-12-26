#ifndef TAC_OPTIMIZER_HPP
#define TAC_OPTIMIZER_HPP

#include <cstddef>
#include <vector>

#include "SDT/SDTAttributes.hpp"

namespace zara::opt {

struct OptimizationStats {
  std::size_t instructionsBefore{0};
  std::size_t instructionsAfter{0};
  std::size_t folded{0};
  std::size_t eliminated{0};
  std::size_t hoisted{0};
};

// Week 8 optimization passes over the Week 7 three-address code.
// The input instruction vector is never modified; a new vector is returned.
class TACOptimizer {
public:
  [[nodiscard]] static std::vector<zara::sdt::IRInstruction>
  optimize(const std::vector<zara::sdt::IRInstruction> &code);

  [[nodiscard]] static std::vector<zara::sdt::IRInstruction>
  optimize(const std::vector<zara::sdt::IRInstruction> &code,
           OptimizationStats &stats);
};

} // namespace zara::opt

#endif // TAC_OPTIMIZER_HPP
