// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/visitor.hh"

namespace termface::core {

  //*-- ExprVisitor
  ExprVisitor::~ExprVisitor() = default;

  void ExprVisitor::visit(const ExprR &) {}

  void ExprVisitor::visit(const AppExpr &expr) { visit(static_cast<const ExprR &>(expr)); }

  void ExprVisitor::visit(const OpAppExpr &expr) { visit(static_cast<const AppExpr &>(expr)); }

  void ExprVisitor::visit(const UFAppExpr &expr) { visit(static_cast<const AppExpr &>(expr)); }

  void ExprVisitor::visit(const Constant &expr) { visit(static_cast<const ExprR &>(expr)); }

  void ExprVisitor::visit(const Literal &expr) { visit(static_cast<const ExprR &>(expr)); }

  void ExprVisitor::visit(const QuantifiedExpr &expr) { visit(static_cast<const ExprR &>(expr)); }

  //*-- SortVisitor
  SortVisitor::~SortVisitor() = default;

  void SortVisitor::visit(const SortR &) {}

  void SortVisitor::visit(const NamedSort &sort) { visit(static_cast<const SortR &>(sort)); }

  void SortVisitor::visit(const BoolSort &sort) { visit(static_cast<const NamedSort &>(sort)); }

  void SortVisitor::visit(const IntSort &sort) { visit(static_cast<const NamedSort &>(sort)); }

  void SortVisitor::visit(const RealSort &sort) { visit(static_cast<const NamedSort &>(sort)); }

  void SortVisitor::visit(const BitVecSort &sort) { visit(static_cast<const SortR &>(sort)); }

  void SortVisitor::visit(const UninterpretedSort &sort) { visit(static_cast<const NamedSort &>(sort)); }

  void SortVisitor::visit(const EnumSort &sort) { visit(static_cast<const NamedSort &>(sort)); }

  void SortVisitor::visit(const DatatypeSort &sort) { visit(static_cast<const NamedSort &>(sort)); }

  void SortVisitor::visit(const UFSort &sort) { visit(static_cast<const SortR &>(sort)); }

  void SortVisitor::visit(const ArraySort &sort) { visit(static_cast<const SortR &>(sort)); }

  void SortVisitor::visit(const SizedArraySort &sort) { visit(static_cast<const SortR &>(sort)); }

} // namespace termface::core
