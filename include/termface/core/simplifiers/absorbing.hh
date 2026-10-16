// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include "termface/core/simplifier.hh"

namespace termface::core {

  //*-- AbsorbingElementSimplifier
  class AbsorbingElementSimplifier final: public SimplificationRule {
  public:
    explicit AbsorbingElementSimplifier(Context &context) : SimplificationRule(context) {}

    Expr apply(const Expr &expr) const override;
  };

} // namespace termface::core
