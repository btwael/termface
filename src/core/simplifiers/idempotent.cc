// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/simplifiers/idempotent.hh"

#include <algorithm>
#include <utility>

namespace termface::core {

  //*-- IdempotentSimplifier
  Expr IdempotentSimplifier::apply(const Expr &expr) const {
    auto application = std::dynamic_pointer_cast<OpAppExpr>(expr);
    if(!application) { return expr; }

    const auto &op = *application->$operator();
    if(!op.idempotent() || !op.commutative()) { return expr; }

    std::vector<Expr> unique;
    unique.reserve(application->arguments().size());
    bool changed = false;
    for(const auto &argument: application->arguments()) {
      auto duplicate =
              std::ranges::find_if(unique, [&argument](const Expr &existing) { return argument->sy_equals(existing); });
      if(duplicate == unique.end()) {
        unique.push_back(argument);
      } else {
        changed = true;
      }
    }

    if(!changed) { return expr; }
    if(unique.size() == 1) { return unique.front(); }
    return std::make_shared<OpAppExpr>(application->$operator(), std::move(unique), _context);
  }

} // namespace termface::core
