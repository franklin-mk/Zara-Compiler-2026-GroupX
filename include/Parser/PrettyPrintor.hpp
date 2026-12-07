#ifndef PARSER_PRETTYPRINTOR_HPP
#define PARSER_PRETTYPRINTOR_HPP

#include <iostream>
#include <string>

#include "Parser/AST.hpp"

struct PrettyPrintor {
  [[nodiscard]] std::string format(const zara::ast::Program &program) const;
  [[nodiscard]] std::string format(const ProgramPtr &program) const;

  void print(const zara::ast::Program &program,
             std::ostream &outputStream = std::cout) const;
  void print(const ProgramPtr &program,
             std::ostream &outputStream = std::cout) const;
};

#endif // PARSER_PRETTYPRINTOR_HPP
