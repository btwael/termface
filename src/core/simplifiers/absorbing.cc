// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/simplifiers/absorbing.hh"

namespace termface::core {

  //*-- AbsorbingElementSimplifier
  Expr AbsorbingElementSimplifier::apply(const Expr &expr) const {
    auto application = std::dynamic_pointer_cast<OpAppExpr>(expr);
    if(!application) { return expr; }

    const auto &absorbing = application->$operator()->absorbing();
    if(!absorbing) { return expr; }

    for(const auto &argument: application->arguments()) {
      auto literal = std::dynamic_pointer_cast<Literal>(argument);
      if(literal && (*absorbing)->equals(literal->value())) { return (*absorbing)->expr(); }
    }
    return expr;
  }

} // namespace termface::core
