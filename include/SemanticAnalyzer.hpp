#ifndef SEMANTIC_ANALYZER_HPP
#define SEMANTIC_ANALYZER_HPP

#include "Analyzer/SemanticContext.hpp"
#include "Parser/AST.hpp"

namespace zara::semantic {

// Orchestrates semantic analysis passes. The heavy lifting lives in dedicated
// analyzer classes (DeclarationCollector, StatementAnalyzer,
// ExpressionAnalyzer) which all operate on a shared SemanticContext.
class SemanticAnalyzer {
public:
  void analyze(const zara::ast::Program &program);

  [[nodiscard]] bool hasErrors() const noexcept { return context_.hasErrors(); }
  [[nodiscard]] const std::vector<SemanticError> &errors() const noexcept {
    return context_.errors();
  }

  // Access to shared context (useful for tests or advanced tooling).
  [[nodiscard]] SemanticContext &context() noexcept { return context_; }
  [[nodiscard]] const SemanticContext &context() const noexcept {
    return context_;
  }

private:
  SemanticContext context_;
};

} // namespace zara::semantic

#endif // SEMANTIC_ANALYZER_HPP
