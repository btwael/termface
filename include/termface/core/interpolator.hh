// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include "termface/core/expr.hh"
#include "termface/core/solver.hh"

namespace termface::core {

  //*-- InterpolationResult
  struct InterpolationResult {
    /// Satisfiability of A and B together. Unknown also covers unsupported interpolation problems.
    CheckResult result = CheckResult::unknown;
    /// Non-null exactly when result is unsat: A implies interpolant, and interpolant and B are unsatisfiable.
    /// Only symbols shared by A and B may occur freely in the interpolant.
    Expr interpolant;
  };

  //*-- Interpolator
  class Interpolator {
  public:
    explicit Interpolator(Context &context) : _context(context) {}

    virtual ~Interpolator();

    Context &context() const { return _context; }

    /// Computes a binary Craig interpolant for A and B. Each call is independent.
    /// Both inputs must be Boolean formulas from this context; invalid inputs throw std::invalid_argument.
    /// A satisfiable pair has no interpolant and returns sat. An inconclusive computation returns unknown.
    virtual InterpolationResult interpolate(Expr a, Expr b) = 0;

  private:
    Context &_context;
  };

} // namespace termface::core
