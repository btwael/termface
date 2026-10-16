// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/simplifiers/involutive.hh"

namespace termface::core {

  //*-- InvolutiveSimplifier
  Expr InvolutiveSimplifier::apply(const Expr &expr) const {
    auto outer = std::dynamic_pointer_cast<OpAppExpr>(expr);
    if(!outer || !outer->$operator()->involutive() || outer->arguments().size() != 1) { return expr; }

    auto inner = std::dynamic_pointer_cast<OpAppExpr>(outer->arguments().front());
    if(!inner || inner->$operator() != outer->$operator() || inner->arguments().size() != 1) { return expr; }
    return inner->arguments().front();
  }

} // namespace termface::core
