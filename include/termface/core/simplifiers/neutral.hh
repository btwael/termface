// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include "termface/core/simplifier.hh"

namespace termface::core {

  //*-- NeutralElementSimplifier
  class NeutralElementSimplifier final: public SimplificationRule {
  public:
    explicit NeutralElementSimplifier(Context &context) : SimplificationRule(context) {}

    Expr apply(const Expr &expr) const override;
  };

} // namespace termface::core
