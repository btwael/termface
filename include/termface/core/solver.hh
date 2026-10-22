// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <cstddef>
#include <vector>
#include "termface/core/expr.hh"
#include "termface/core/model.hh"
#include "termface/core/solver.hh"

namespace termface::core {

  //*-- CheckResult
  enum class CheckResult { sat, unsat, unknown };

  //*-- Solver
  class Solver {
  public:
    explicit Solver(Context &context) : _context(context) {}

    virtual ~Solver();

    //*- getters

    Context &context() const { return _context; }

    //*- methods

    /// Limits each check and QE call in milliseconds; zero disables the limit.
    virtual void set_timeout(unsigned timeout_ms) = 0;

    virtual void reset() = 0;

    virtual void push() = 0;

    virtual void pop(std::size_t levels = 1) = 0;

    virtual void add(Expr formula) = 0;

    virtual void add(std::vector<Expr> formulas) = 0;

    virtual CheckResult check() = 0;

    virtual CheckResult check(std::vector<Expr> assumptions) = 0;

    virtual Model model() const = 0;

    /// Returns an unsatisfiable subset of the assertions and assumptions used by the latest check.
    virtual std::vector<Expr> unsat_core() const = 0;

    /// Eliminates the outer existential quantifier and returns an equivalent formula.
    /// Throws if QE times out or its result cannot be represented.
    virtual Expr qe(Expr formula) = 0;

    virtual std::unique_ptr<Solver> clone() const = 0;

  private:
    Context &_context;
  };

} // namespace termface::core
