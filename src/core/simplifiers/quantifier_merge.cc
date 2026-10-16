// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/simplifiers/quantifier_merge.hh"

#include <utility>

namespace termface::core {

  //*-- QuantifierMergeSimplifier
  Expr QuantifierMergeSimplifier::apply(const Expr &expr) const {
    auto outer = std::dynamic_pointer_cast<QuantifiedExpr>(expr);
    if(!outer) { return expr; }
    auto inner = std::dynamic_pointer_cast<QuantifiedExpr>(outer->formula());
    if(!inner || inner->quantifier() != outer->quantifier()) { return expr; }

    std::vector<Expr> variables;
    variables.reserve(outer->variables().size() + inner->variables().size());
    variables.insert(variables.end(), outer->variables().begin(), outer->variables().end());
    variables.insert(variables.end(), inner->variables().begin(), inner->variables().end());
    return std::make_shared<QuantifiedExpr>(outer->quantifier(), std::move(variables), inner->formula(), _context);
  }

} // namespace termface::core
