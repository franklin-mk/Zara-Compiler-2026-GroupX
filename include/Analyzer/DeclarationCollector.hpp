#ifndef DECLARATION_COLLECTOR_HPP
#define DECLARATION_COLLECTOR_HPP

#include "Analyzer/SemanticContext.hpp"
#include "Parser/AST.hpp"

namespace zara::semantic {

class DeclarationCollector {
public:
  explicit DeclarationCollector(SemanticContext &context) : context_(context) {}

  void collect(const zara::ast::Program &program);

private:
  SemanticContext &context_;
};

} // namespace zara::semantic

#endif // DECLARATION_COLLECTOR_HPP
