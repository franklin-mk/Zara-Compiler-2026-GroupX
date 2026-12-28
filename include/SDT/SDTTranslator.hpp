#ifndef SDT_TRANSLATOR_HPP
#define SDT_TRANSLATOR_HPP

#include <string>
#include <unordered_map>
#include <unordered_set>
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
  struct OverloadEntry {
    std::vector<std::string> paramTypeNames;
    std::vector<zara::semantic::Type> paramTypes;
    std::string symbol;
    zara::semantic::Type returnType;
    std::string ownerClass;
  };

  struct FieldEntry {
    std::string name;
    std::string typeName;
  };

  [[nodiscard]] std::string newTemp();
  [[nodiscard]] std::string newLabel(const std::string &prefix = "L");
  static void appendCode(std::vector<IRInstruction> &dest,
                         const std::vector<IRInstruction> &src);

  void pushScope();
  void popScope();
  void declareVar(const std::string &name,
                  const zara::semantic::Type &type);
  [[nodiscard]] zara::semantic::Type lookupVar(const std::string &name) const;

  void collectOverloads(const zara::ast::Program &program);
  [[nodiscard]] std::string
  symbolFor(const std::string &baseName,
            const std::vector<std::string> &paramTypeNames) const;
  [[nodiscard]] const OverloadEntry *
  selectOverload(const std::vector<const OverloadEntry *> &candidates,
                 const std::vector<zara::semantic::Type> &argTypes) const;
  [[nodiscard]] std::vector<const OverloadEntry *>
  visibleMethodOverloads(const std::string &className,
                         const std::string &methodName) const;
  [[nodiscard]] zara::semantic::Type
  fieldType(const std::string &className, const std::string &fieldName) const;
  [[nodiscard]] std::string ownerOfField(const std::string &className,
                                         const std::string &fieldName) const;
  [[nodiscard]] bool isShadowedField(const std::string &className,
                                     const std::string &fieldName) const;
  [[nodiscard]] std::string
  qualifyField(const std::string &className,
               const std::string &fieldName) const;
  [[nodiscard]] std::vector<IRInstruction>
  translateStackInitializer(const std::string &stackPlace,
                            const zara::ast::InitializerListExpr &list);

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
  std::string currentClass_;
  std::unordered_map<std::string, std::string> classParents_;
  std::unordered_map<std::string, std::vector<OverloadEntry>> freeOverloads_;
  std::unordered_map<std::string, std::vector<OverloadEntry>> methodOverloads_;
  std::unordered_set<std::string> overloadedNames_;
  std::unordered_map<std::string, std::vector<FieldEntry>> classFieldDecls_;
};

} // namespace zara::sdt

#endif // SDT_TRANSLATOR_HPP
