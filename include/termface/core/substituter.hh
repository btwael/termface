// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>
#include "termface/core/visitor.hh"

namespace termface::core {

  enum class SubstitutionMode { syntactic, free_constants };

  //*-- Substituter
  class Substituter: public ExprVisitor {
  public:
    Substituter(Context &context, std::unordered_map<Expr, Expr> substitutions,
                SubstitutionMode mode = SubstitutionMode::syntactic)
        : _context(context), _substitutions(std::move(substitutions)), _mode(mode) {}

    //*- methods

    Expr substitute(const Expr &expr);

    void visit(const OpAppExpr &expr) override;
    void visit(const UFAppExpr &expr) override;
    void visit(const QuantifiedExpr &expr) override;
    void visit(const ExprR &expr) override;

  private:
    Expr _substitute(const Expr &expr);

    Expr _current_expr() const { return _expr_stack.back(); }

    std::optional<Expr> _lookup(const Expr &expr) const;

    std::vector<Expr> _substitute_args(const std::vector<Expr> &args, bool &changed);

    Context &_context;
    std::unordered_map<Expr, Expr> _substitutions;
    SubstitutionMode _mode;
    std::vector<std::pair<Expr, Expr>> _bindings; // Original binder -> fresh binder, in scope order.
    std::vector<Expr> _expr_stack;
    std::optional<Expr> _result;
  };

} // namespace termface::core
