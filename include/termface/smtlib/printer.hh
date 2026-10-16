// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <ostream>

#include "termface/smtlib/ast.hh"

namespace termface::smtlib {

  //*-- Printer
  /// Prints canonical spacing, preserving syntax, quoting and literal spelling.
  class Printer {
  public:
    explicit Printer(std::ostream &out) : _out(out) {}

    //*- methods

    void print(const Script &script);
    void print(const Command &command);
    void print(const Term &term);
    void print(const Sort &sort);
    void print(const Identifier &identifier);
    void print(const QualifiedIdentifier &identifier);
    void print(const Symbol &symbol);
    void print(const Literal &literal);
    void print(const SExpr &expr);
    void print(const Attribute &attribute);

  private:
    void _print_token(const Token &token);
    void _print_string(const std::string &text);
    void _print_variable(const SortedVariable &variable);
    void _print_pattern(const Pattern &pattern);
    void _print_function(const FunctionDeclaration &declaration);
    void _print_datatype(const DatatypeDeclaration &declaration);

    template<typename Range, typename F>
    void _separated(const Range &values, F print_value) {
      bool first = true;
      for(const auto &value: values) {
        if(!first) { _out << ' '; }
        first = false;
        print_value(value);
      }
    }

    template<typename Range, typename F>
    void _list(const Range &values, F print_value) {
      _out << '(';
      _separated(values, print_value);
      _out << ')';
    }

    std::ostream &_out;
  };

  std::string to_string(const Script &script);
  std::string to_string(const Command &command);
  std::string to_string(const Term &term);
  std::string to_string(const Sort &sort);

} // namespace termface::smtlib
