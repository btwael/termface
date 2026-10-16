// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/simplifiers/quantifier_unused.hh"

#include <algorithm>
#include <utility>

#include "termface/core/context.hh"

namespace termface::core {

  //*-- QuantifierUnusedSimplifier
  Expr QuantifierUnusedSimplifier::apply(const Expr &expr) const {
    auto quantified = std::dynamic_pointer_cast<QuantifiedExpr>(expr);
    if(!quantified) { return expr; }

    auto free_variables = _context.free_variables(quantified->formula());
    std::vector<Expr> kept;
    kept.reserve(quantified->variables().size());
    for(const auto &variable: quantified->variables()) {
      if(std::ranges::any_of(free_variables, [&variable](const Expr &free) { return variable->sy_equals(free); })) {
        kept.push_back(variable);
      }
    }

    if(kept.size() == quantified->variables().size()) { return expr; }
    if(kept.empty()) { return quantified->formula(); }
    return std::make_shared<QuantifiedExpr>(quantified->quantifier(), std::move(kept), quantified->formula(), _context);
  }

} // namespace termface::core
