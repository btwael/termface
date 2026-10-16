// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <iosfwd>
#include <string>

#include "termface/core/visitor.hh"

namespace termface::core {

  //*-- Printer
  class Printer: public ExprVisitor, public SortVisitor {
  public:
    explicit Printer(std::ostream &out) : _out(out) {}

    //*- methods

    void print(const Expr &expr);
    void print(const Sort &sort);

    void visit(const Constant &expr) override;
    void visit(const Literal &expr) override;
    void visit(const OpAppExpr &expr) override;
    void visit(const UFAppExpr &expr) override;
    void visit(const QuantifiedExpr &expr) override;
    void visit(const ExprR &expr) override;

    void visit(const BoolSort &sort) override;
    void visit(const IntSort &sort) override;
    void visit(const RealSort &sort) override;
    void visit(const BitVecSort &sort) override;
    void visit(const UninterpretedSort &sort) override;
    void visit(const EnumSort &sort) override;
    void visit(const DatatypeSort &sort) override;
    void visit(const UFSort &sort) override;
    void visit(const ArraySort &sort) override;
    void visit(const SizedArraySort &sort) override;
    void visit(const SortR &sort) override;

  private:
    void _print_arguments(const std::vector<Expr> &arguments);
    void _print_variable_binding(const Expr &variable);

    std::ostream &_out;
  };

  std::string to_string(const Expr &expr);
  std::string to_string(const Sort &sort);

} // namespace termface::core
