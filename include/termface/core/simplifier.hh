// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <memory>
#include <unordered_map>
#include <vector>

#include "termface/core/expr.hh"

namespace termface::core {

  class Context;

  //*-- Simplification
  enum class Simplification {
    neutral_elements,
    absorbing_elements,
    idempotent,
    involutive,
    associative_flatten,
    literal_folding,
    ite_elimination,
    quantifier_eliminate_unused,
    quantifier_merge_nested,
  };

  //*-- SimplificationRule
  class SimplificationRule {
  public:
    explicit SimplificationRule(Context &context) : _context(context) {}

    virtual ~SimplificationRule();

    //*- methods

    virtual Expr apply(const Expr &expr) const = 0;

    static std::unique_ptr<SimplificationRule> make(Context &context, Simplification simplification);

  protected:
    Context &_context;
  };

  //*-- Simplifier
  class Simplifier {
  public:
    Simplifier(Context &context, const std::vector<Simplification> &simplifications);

    //*- methods

    Expr simplify(const Expr &expr);

  private:
    Expr _simplify(const Expr &expr);
    Expr _simplify_operator_application(const std::shared_ptr<OpAppExpr> &expr);
    Expr _simplify_function_application(const std::shared_ptr<UFAppExpr> &expr);
    Expr _simplify_quantified(const std::shared_ptr<QuantifiedExpr> &expr);
    Expr _apply_rules(Expr current) const;

    Context &_context;
    std::vector<std::unique_ptr<SimplificationRule>> _rules;
    std::unordered_map<const ExprR *, Expr> _cache;
  };

} // namespace termface::core
