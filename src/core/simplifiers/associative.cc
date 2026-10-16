// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/simplifiers/associative.hh"

#include <utility>
#include "termface/core/context.hh"

namespace termface::core {

  //*-- AssociativeSimplifier
  Expr AssociativeSimplifier::apply(const Expr &expr) const {
    auto application = std::dynamic_pointer_cast<OpAppExpr>(expr);
    if(!application || application->$operator()->associativity() == Associativity::none) { return expr; }

    std::vector<Expr> flattened;
    flattened.reserve(application->arguments().size());
    bool changed = false;
    for(const auto &argument: application->arguments()) {
      auto nested = std::dynamic_pointer_cast<OpAppExpr>(argument);
      if(nested && nested->$operator() == application->$operator()) {
        changed = true;
        flattened.insert(flattened.end(), nested->arguments().begin(), nested->arguments().end());
      } else {
        flattened.push_back(argument);
      }
    }

    if(!changed) { return expr; }
    return _context.apply(*application->$operator(), std::move(flattened));
  }

} // namespace termface::core
