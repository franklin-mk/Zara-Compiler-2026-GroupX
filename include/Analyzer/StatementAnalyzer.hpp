#ifndef STATEMENT_ANALYZER_HPP
#define STATEMENT_ANALYZER_HPP

#include "Parser/AST.hpp"

namespace zara::semantic {

class SemanticContext;

// Analyzes statements/declarations and enforces scoping/return/flow rules.
class StatementAnalyzer {
public:
  StatementAnalyzer(SemanticContext &context, const zara::ast::Stmt &stmt)
      : context_(context), stmt_(stmt) {}

  void operator()(const zara::ast::ExprStmt &node) const;
  void operator()(const zara::ast::VarDeclStmt &node) const;
  void operator()(const zara::ast::BlockStmt &node) const;
  void operator()(const zara::ast::IfStmt &node) const;
  void operator()(const zara::ast::WhileStmt &node) const;
  void operator()(const zara::ast::DoWhileStmt &node) const;
  void operator()(const zara::ast::ForStmt &node) const;
  void operator()(const zara::ast::ReturnStmt &node) const;
  void operator()(const zara::ast::FunctionDeclStmt &node) const;
  void operator()(const zara::ast::ClassDeclStmt &node) const;

  // Shared helpers used by declaration collector / other passes.
  static void analyzeStatement(SemanticContext &context,
                               const zara::ast::Stmt &stmt);
  static void analyzeBlock(SemanticContext &context,
                           const zara::ast::BlockStmt &block,
                           bool createScope = true);
  static void analyzeVarDecl(SemanticContext &context,
                             const zara::ast::VarDeclStmt &decl,
                             bool validateType = true);
  static void analyzeFunctionDecl(SemanticContext &context,
                                  const zara::ast::FunctionDeclStmt &decl,
                                  bool isMethod = false);
  static void analyzeClassDecl(SemanticContext &context,
                               const zara::ast::ClassDeclStmt &decl);

private:
  SemanticContext &context_;
  const zara::ast::Stmt &stmt_;
};

} // namespace zara::semantic

#endif // STATEMENT_ANALYZER_HPP
