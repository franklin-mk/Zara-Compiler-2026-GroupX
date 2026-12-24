#ifndef SDT_TRANSLATOR_HPP
#define SDT_TRANSLATOR_HPP

#include <string>
#include <unordered_map>
#include <vector>

#include "Analyzer/SemanticTypes.hpp"
#include "Parser/AST.hpp"
#include "SDT/SDTAttributes.hpp"

namespace zara::sdt {

class SDTTranslator {
public:
  [[nodiscard]] SynthesizedAttr translate(const zara::ast::Program &program);

  [[nodiscard]] std::string dump(const SynthesizedAttr &root) const;
  [[nodiscard]] const std::vector<IRInstruction> &instructions() const noexcept {
    return instructions_;
  }

  void reset();

private:
  [[nodiscard]] std::string newTemp();
  [[nodiscard]] std::string newLabel(const std::string &prefix = "L");
  static void appendCode(std::vector<IRInstruction> &dest,
                         const std::vector<IRInstruction> &src);

  void pushScope();
  void popScope();
  void declareVar(const std::string &name, const zara::semantic::Type &type);
  [[nodiscard]] zara::semantic::Type lookupVar(const std::string &name) const;

  [[nodiscard]] SynthesizedAttr translateExpr(const zara::ast::Expr &expr);
  [[nodiscard]] SynthesizedAttr translateStmt(const zara::ast::Stmt &stmt);
  [[nodiscard]] SynthesizedAttr translateBlock(const zara::ast::BlockStmt &block);
  [[nodiscard]] SynthesizedAttr
  translateFunction(const zara::ast::FunctionDeclStmt &fn,
                    const std::string &classPrefix = "");

  int tempCounter_{0};
  int labelCounter_{0};
  std::vector<std::unordered_map<std::string, zara::semantic::Type>> scopes_;
  std::vector<IRInstruction> instructions_;
};

} // namespace zara::sdt

#endif // SDT_TRANSLATOR_HPP
