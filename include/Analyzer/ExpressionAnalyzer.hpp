#ifndef EXPRESSION_ANALYZER_HPP
#define EXPRESSION_ANALYZER_HPP

#include "Analyzer/SemanticTypes.hpp"
#include "Parser/AST.hpp"

namespace zara::semantic {

class SemanticContext;
class StatementAnalyzer; // forward, not used directly but keeps passes distinct

// Analyzes expressions and reports type/semantic errors.
class ExpressionAnalyzer {
public:
  ExpressionAnalyzer(SemanticContext &context, const zara::ast::Expr &expr)
      : context_(context), expr_(expr) {}

  Type operator()(const zara::ast::LiteralExpr &node) const;
  Type operator()(const zara::ast::IdentifierExpr &node) const;
  Type operator()(const zara::ast::ThisExpr &node) const;
  Type operator()(const zara::ast::SuperExpr &node) const;
  Type operator()(const zara::ast::UnaryExpr &node) const;
  Type operator()(const zara::ast::BinaryExpr &node) const;
  Type operator()(const zara::ast::AssignExpr &node) const;
  Type operator()(const zara::ast::CallExpr &node) const;
  Type operator()(const zara::ast::MemberAccessExpr &node) const;
  Type operator()(const zara::ast::IndexExpr &node) const;
  Type operator()(const zara::ast::NewExpr &node) const;
  Type operator()(const zara::ast::InitializerListExpr &node) const;

  // Helper used by some node handlers to analyze nested expressions.
  [[nodiscard]] static Type analyzeExpr(SemanticContext &context,
                                        const zara::ast::Expr &expr);

private:
  SemanticContext &context_;
  const zara::ast::Expr &expr_;
};

} // namespace zara::semantic

#endif // EXPRESSION_ANALYZER_HPP
