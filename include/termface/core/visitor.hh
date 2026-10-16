// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include "termface/core/expr.hh"
#include "termface/core/sort.hh"

namespace termface::core {

  //*-- ExprVisitor
  class ExprVisitor {
  public:
    virtual ~ExprVisitor();

    //*- methods

    virtual void visit(const ExprR &expr);
    virtual void visit(const AppExpr &expr);
    virtual void visit(const OpAppExpr &expr);
    virtual void visit(const UFAppExpr &expr);
    virtual void visit(const Constant &expr);
    virtual void visit(const Literal &expr);
    virtual void visit(const QuantifiedExpr &expr);
  };

  //*-- SortVisitor
  class SortVisitor {
  public:
    virtual ~SortVisitor();

    //*- methods

    virtual void visit(const SortR &sort);
    virtual void visit(const NamedSort &sort);
    virtual void visit(const BoolSort &sort);
    virtual void visit(const IntSort &sort);
    virtual void visit(const RealSort &sort);
    virtual void visit(const BitVecSort &sort);
    virtual void visit(const UninterpretedSort &sort);
    virtual void visit(const EnumSort &sort);
    virtual void visit(const DatatypeSort &sort);
    virtual void visit(const UFSort &sort);
    virtual void visit(const ArraySort &sort);
    virtual void visit(const SizedArraySort &sort);
  };

} // namespace termface::core
