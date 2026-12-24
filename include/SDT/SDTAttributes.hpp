#ifndef SDT_ATTRIBUTES_HPP
#define SDT_ATTRIBUTES_HPP

#include <string>
#include <vector>

#include "Analyzer/SemanticTypes.hpp"

namespace zara::sdt {

struct IRInstruction {
  std::string op;
  std::string arg1;
  std::string arg2;
  std::string result;

  [[nodiscard]] std::string toString() const;
};

struct SynthesizedAttr {
  std::string place;
  zara::semantic::Type type{zara::semantic::Type::Unknown()};
  std::vector<IRInstruction> code;
};

} // namespace zara::sdt

#endif // SDT_ATTRIBUTES_HPP
