// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include "termface/core/interpolator.hh"

namespace termface::solvers::z3 {

  //*-- Interpolator
  /// Binary interpolation through Spacer Horn clauses for quantifier-free formulas.
  /// A false B returns true; otherwise a false A returns false, after validating both inputs.
  /// Other inputs containing uninterpreted functions or quantifiers return unknown. Other theories are supported
  /// to the extent Spacer and the expression decoder can handle them; failures return unknown.
  /// Returned interpolants are checked for shared vocabulary and both Craig conditions.
  class Interpolator: public core::Interpolator {
  public:
    /// timeout_ms limits each Z3 query; zero means no timeout.
    explicit Interpolator(core::Context &context, unsigned timeout_ms = 0)
        : core::Interpolator(context), _timeout_ms(timeout_ms) {}

    core::InterpolationResult interpolate(core::Expr a, core::Expr b) override;

  private:
    unsigned _timeout_ms;
  };

} // namespace termface::solvers::z3
