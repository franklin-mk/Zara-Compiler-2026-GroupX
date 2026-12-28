#include "Parser/PrettyPrintor.hpp"

#include <format>
#include <sstream>
#include <string_view>
#include <variant>

namespace {
using namespace zara::ast;

[[nodiscard]] std::string escapeStringForDisplay(std::string_view rawText) {
  std::string escapedText;
  escapedText.reserve(rawText.size());
  for (char character : rawText) {
    switch (character) {
    case '\\':
      escapedText += "\\\\";
      break;
    case '"':
      escapedText += "\\\"";
      break;
    case '\n':
      escapedText += "\\n";
      break;
    case '\t':
      escapedText += "\\t";
      break;
    case '\r':
      escapedText += "\\r";
      break;
    default:
      escapedText += character;
      break;
    }
  }
  return escapedText;
}

class SyntaxTreeFormatter {
private:
  std::ostringstream formattedOutput_;

  struct NodePrintVisitor {
    SyntaxTreeFormatter &formatter;
    const std::string &indentPrefix;
    bool isLastChild;
    size_t line;
    size_t column;

    [[nodiscard]] std::string childIndent() const {
      return buildChildIndentPrefix(indentPrefix, isLastChild);
    }

    // Statements & Declarations
    void operator()(const ExprStmt &exprStmt) const {
      formatter.appendNodeLine(indentPrefix, isLastChild,
                               std::format("ExprStmt [{}:{}]", line, column));
      if (exprStmt.expression) {
        formatter.appendNode(*exprStmt.expression, childIndent(), true);
      }
    }

    void operator()(const VarDeclStmt &varDecl) const {
      formatter.appendVariableDeclaration(varDecl, line, column, indentPrefix,
                                          isLastChild);
    }

    void operator()(const BlockStmt &blockStmt) const {
      formatter.appendBlockStatement(blockStmt, line, column, indentPrefix,
                                     isLastChild);
    }

    void operator()(const IfStmt &ifStmt) const {
      formatter.appendNodeLine(indentPrefix, isLastChild,
                               std::format("IfStmt [{}:{}]", line, column));
      const std::string nextIndent = childIndent();
      const bool hasElseBranch = (ifStmt.elseBranch != nullptr);
      formatter.appendLabeled("Condition", *ifStmt.condition, nextIndent,
                              false);
      formatter.appendLabeled("Then", *ifStmt.thenBranch, nextIndent,
                              !hasElseBranch);
      if (hasElseBranch) {
        formatter.appendLabeled("Else", *ifStmt.elseBranch, nextIndent, true);
      }
    }

    void operator()(const WhileStmt &whileStmt) const {
      formatter.appendNodeLine(indentPrefix, isLastChild,
                               std::format("WhileStmt [{}:{}]", line, column));
      const std::string nextIndent = childIndent();
      formatter.appendLabeled("Condition", *whileStmt.condition, nextIndent,
                              false);
      formatter.appendLabeled("Body", *whileStmt.body, nextIndent, true);
    }

    void operator()(const DoWhileStmt &doWhileStmt) const {
      formatter.appendNodeLine(
          indentPrefix, isLastChild,
          std::format("DoWhileStmt [{}:{}]", line, column));
      const std::string nextIndent = childIndent();
      formatter.appendLabeled("Body", *doWhileStmt.body, nextIndent, false);
      formatter.appendLabeled("Condition", *doWhileStmt.condition, nextIndent,
                              true);
    }

    void operator()(const ForStmt &forStmt) const {
      formatter.appendNodeLine(indentPrefix, isLastChild,
                               std::format("ForStmt [{}:{}]", line, column));
      const std::string nextIndent = childIndent();
      if (forStmt.initializer) {
        formatter.appendLabeled("Initializer", *forStmt.initializer, nextIndent,
                                false);
      } else {
        formatter.appendNodeLine(nextIndent, false, "Initializer: <none>");
      }
      if (forStmt.condition) {
        formatter.appendLabeled("Condition", *forStmt.condition, nextIndent,
                                false);
      } else {
        formatter.appendNodeLine(nextIndent, false, "Condition: <none>");
      }
      if (forStmt.update) {
        formatter.appendLabeled("Update", *forStmt.update, nextIndent, false);
      } else {
        formatter.appendNodeLine(nextIndent, false, "Update: <none>");
      }
      formatter.appendLabeled("Body", *forStmt.body, nextIndent, true);
    }

    void operator()(const ReturnStmt &returnStmt) const {
      formatter.appendNodeLine(indentPrefix, isLastChild,
                               std::format("ReturnStmt [{}:{}]", line, column));
      if (returnStmt.value) {
        formatter.appendNode(*returnStmt.value, childIndent(), true);
      }
    }

    void operator()(const FunctionDeclStmt &functionDecl) const {
      formatter.appendFunctionDeclaration(functionDecl, line, column,
                                            indentPrefix, isLastChild);
    }

    void operator()(const ClassDeclStmt &classDecl) const {
      std::string classHeader =
          std::format("ClassDecl (name: {}", classDecl.name);
      if (classDecl.baseClass) {
        classHeader += std::format(", extends: {}", *classDecl.baseClass);
      }
      classHeader += std::format(") [{}:{}]", line, column);
      formatter.appendNodeLine(indentPrefix, isLastChild, classHeader);

      const std::string nextIndent = childIndent();
      formatter.appendNodeLine(
          nextIndent, false,
          std::format("Fields ({})", classDecl.fields.size()));
      const std::string fieldIndentPrefix =
          buildChildIndentPrefix(nextIndent, false);
      for (size_t index = 0; index < classDecl.fields.size(); ++index) {
        const auto &field = classDecl.fields[index];
        formatter.appendVariableDeclaration(
            field, field.line, field.column, fieldIndentPrefix,
            index + 1 == classDecl.fields.size());
      }

      formatter.appendNodeLine(
          nextIndent, true,
          std::format("Methods ({})", classDecl.methods.size()));
      const std::string methodIndentPrefix =
          buildChildIndentPrefix(nextIndent, true);
      for (size_t index = 0; index < classDecl.methods.size(); ++index) {
        const auto &method = classDecl.methods[index];
        formatter.appendFunctionDeclaration(
            method, method.line, method.column, methodIndentPrefix,
            index + 1 == classDecl.methods.size());
      }
    }

    // Expressions
    void operator()(const LiteralExpr &literalExpr) const {
      const std::string displayValue =
          literalExpr.kind == LiteralKind::STRING
              ? std::format("\"{}\"",
                            escapeStringForDisplay(literalExpr.value))
              : literalExpr.value;
      formatter.appendNodeLine(
          indentPrefix, isLastChild,
          std::format("Literal ({}: {}) [{}:{}]",
                      literalKindToString(literalExpr.kind), displayValue, line,
                      column));
    }

    void operator()(const IdentifierExpr &identifierExpr) const {
      formatter.appendNodeLine(indentPrefix, isLastChild,
                               std::format("Identifier ({}) [{}:{}]",
                                           identifierExpr.name, line, column));
    }

    void operator()(const ThisExpr &) const {
      formatter.appendNodeLine(indentPrefix, isLastChild,
                               std::format("This [{}:{}]", line, column));
    }

    void operator()(const SuperExpr &) const {
      formatter.appendNodeLine(indentPrefix, isLastChild,
                               std::format("Super [{}:{}]", line, column));
    }

    void operator()(const UnaryExpr &unaryExpr) const {
      formatter.appendNodeLine(
          indentPrefix, isLastChild,
          std::format("UnaryExpr ({}) [{}:{}]",
                      operatorToString(unaryExpr.operatorType), line, column));
      formatter.appendNode(*unaryExpr.operand, childIndent(), true);
    }

    void operator()(const BinaryExpr &binaryExpr) const {
      formatter.appendNodeLine(
          indentPrefix, isLastChild,
          std::format("BinaryExpr ({}) [{}:{}]",
                      operatorToString(binaryExpr.operatorType), line, column));
      const std::string nextIndent = childIndent();
      formatter.appendNode(*binaryExpr.left, nextIndent, false);
      formatter.appendNode(*binaryExpr.right, nextIndent, true);
    }

    void operator()(const AssignExpr &assignExpr) const {
      formatter.appendNodeLine(
          indentPrefix, isLastChild,
          std::format("AssignExpr (=) [{}:{}]", line, column));
      const std::string nextIndent = childIndent();
      formatter.appendLabeled("Target", *assignExpr.target, nextIndent, false);
      formatter.appendLabeled("Value", *assignExpr.value, nextIndent, true);
    }

    void operator()(const CallExpr &callExpr) const {
      formatter.appendNodeLine(
          indentPrefix, isLastChild,
          std::format("CallExpr ({} args) [{}:{}]", callExpr.arguments.size(),
                      line, column));
      const std::string nextIndent = childIndent();
      formatter.appendLabeled("Callee", *callExpr.callee, nextIndent,
                              callExpr.arguments.empty());
      if (!callExpr.arguments.empty()) {
        formatter.appendNodeLine(nextIndent, true, "Arguments");
        formatter.appendNodeList(callExpr.arguments,
                                 buildChildIndentPrefix(nextIndent, true));
      }
    }

    void operator()(const MemberAccessExpr &memberAccessExpr) const {
      formatter.appendNodeLine(indentPrefix, isLastChild,
                               std::format("MemberAccess (.{}) [{}:{}]",
                                           memberAccessExpr.member, line,
                                           column));
      formatter.appendNode(*memberAccessExpr.object, childIndent(), true);
    }

    void operator()(const IndexExpr &indexExpr) const {
      formatter.appendNodeLine(indentPrefix, isLastChild,
                               std::format("IndexExpr [{}:{}]", line, column));
      const std::string nextIndent = childIndent();
      formatter.appendLabeled("Array", *indexExpr.array, nextIndent, false);
      formatter.appendLabeled("Index", *indexExpr.index, nextIndent, true);
    }

    void operator()(const NewExpr &newExpr) const {
      const std::string nextIndent = childIndent();
      if (newExpr.isArrayAllocation) {
        formatter.appendNodeLine(indentPrefix, isLastChild,
                                 std::format("NewArrayExpr (type: {}) [{}:{}]",
                                             newExpr.typeName, line, column));
        formatter.appendLabeled("Size", *newExpr.arraySize, nextIndent, true);
      } else {
        formatter.appendNodeLine(
            indentPrefix, isLastChild,
            std::format("NewExpr (type: {}, {} args) [{}:{}]", newExpr.typeName,
                        newExpr.arguments.size(), line, column));
        formatter.appendNodeList(newExpr.arguments, nextIndent);
      }
    }

    void operator()(const InitializerListExpr &initializerListExpr) const {
      formatter.appendNodeLine(
          indentPrefix, isLastChild,
          std::format("InitializerList ({} elements) [{}:{}]",
                      initializerListExpr.elements.size(), line, column));
      formatter.appendNodeList(initializerListExpr.elements, childIndent());
    }
  };

  void appendNodeLine(const std::string &indentPrefix, bool isLastChild,
                      std::string_view nodeDescription) {
    formattedOutput_ << indentPrefix << (isLastChild ? "└── " : "├── ")
                     << nodeDescription << '\n';
  }

  [[nodiscard]] static std::string
  buildChildIndentPrefix(const std::string &indentPrefix, bool isLastChild) {
    return indentPrefix + (isLastChild ? "    " : "│   ");
  }

  template <typename NodeT>
  void appendLabeled(std::string_view label, const NodeT &node,
                     const std::string &indentPrefix, bool isLastChild) {
    appendNodeLine(indentPrefix, isLastChild, label);
    appendNode(node, buildChildIndentPrefix(indentPrefix, isLastChild), true);
  }

  template <typename PtrContainer>
  void appendNodeList(const PtrContainer &items,
                      const std::string &indentPrefix) {
    for (size_t index = 0; index < items.size(); ++index) {
      appendNode(*items[index], indentPrefix, index + 1 == items.size());
    }
  }

  void appendVariableDeclaration(const VarDeclStmt &varDecl, size_t line,
                                 size_t column,
                                 const std::string &indentPrefix,
                                 bool isLastChild) {
    appendNodeLine(indentPrefix, isLastChild,
                   std::format("VarDecl (type: {}, name: {}) [{}:{}]",
                               varDecl.typeName, varDecl.name, line, column));
    if (varDecl.initializer) {
      appendLabeled("Initializer", *varDecl.initializer,
                    buildChildIndentPrefix(indentPrefix, isLastChild), true);
    }
  }

  void appendBlockStatement(const BlockStmt &blockStmt, size_t line,
                            size_t column, const std::string &indentPrefix,
                            bool isLastChild) {
    appendNodeLine(indentPrefix, isLastChild,
                   std::format("BlockStmt ({} statements) [{}:{}]",
                               blockStmt.statements.size(), line, column));
    appendNodeList(blockStmt.statements,
                   buildChildIndentPrefix(indentPrefix, isLastChild));
  }

  void appendFunctionDeclaration(const FunctionDeclStmt &functionDecl,
                                 size_t line, size_t column,
                                 const std::string &indentPrefix,
                                 bool isLastChild) {
    std::string signatureHeader =
        std::format("FunctionDecl (name: {}", functionDecl.name);
    if (functionDecl.returnType) {
      signatureHeader +=
          std::format(", returnType: {}", *functionDecl.returnType);
    }
    signatureHeader += std::format(") [{}:{}]", line, column);
    appendNodeLine(indentPrefix, isLastChild, signatureHeader);

    const std::string childIndentPrefix =
        buildChildIndentPrefix(indentPrefix, isLastChild);
    appendNodeLine(
        childIndentPrefix, false,
        std::format("Parameters ({})", functionDecl.parameters.size()));
    const std::string parameterIndentPrefix =
        buildChildIndentPrefix(childIndentPrefix, false);
    for (size_t index = 0; index < functionDecl.parameters.size(); ++index) {
      const auto &parameter = functionDecl.parameters[index];
      appendNodeLine(
          parameterIndentPrefix, index + 1 == functionDecl.parameters.size(),
          std::format("Param (type: {}, name: {}) [{}:{}]", parameter.typeName,
                      parameter.name, parameter.line, parameter.column));
    }
    appendBlockStatement(functionDecl.body, functionDecl.body.line,
                         functionDecl.body.column, childIndentPrefix, true);
  }

  void appendNode(const Stmt &statement, const std::string &indentPrefix,
                  bool isLastChild) {
    std::visit(NodePrintVisitor{*this, indentPrefix, isLastChild, statement.line,
                                statement.column},
               statement.node);
  }

  void appendNode(const Expr &expression, const std::string &indentPrefix,
                  bool isLastChild) {
    std::visit(NodePrintVisitor{*this, indentPrefix, isLastChild,
                                expression.line, expression.column},
               expression.node);
  }

public:
  void appendProgram(const Program &program) {
    formattedOutput_ << std::format("Program ({} statements)\n",
                                    program.statements.size());
    appendNodeList(program.statements, "");
  }

  [[nodiscard]] std::string buildString() const {
    return formattedOutput_.str();
  }
};
} // namespace

std::string PrettyPrintor::format(const Program &program) const {
  SyntaxTreeFormatter formatter;
  formatter.appendProgram(program);
  return formatter.buildString();
}

std::string PrettyPrintor::format(const ProgramPtr &program) const {
  if (!program) {
    return "<null AST>\n";
  }
  return format(*program);
}

void PrettyPrintor::print(const Program &program,
                          std::ostream &outputStream) const {
  outputStream << format(program);
}

void PrettyPrintor::print(const ProgramPtr &program,
                          std::ostream &outputStream) const {
  outputStream << format(program);
}
