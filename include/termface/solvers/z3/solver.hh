// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <optional>
#include <vector>
#include <z3++.h>
#include "termface/core/solver.hh"

namespace termface::solvers::z3 {

  class ExprEncoder;

  //*-- Solver
  class Solver: public core::Solver {
  public:
    explicit Solver(core::Context &context, bool unsat_cores = false);

    ~Solver() override;

    //*- methods

    void set_timeout(unsigned timeout_ms) override;
    void reset() override;
    void push() override;
    void pop(std::size_t levels = 1) override;
    void add(core::Expr formula) override;
    void add(std::vector<core::Expr> formulas) override;
    core::CheckResult check() override;
    core::CheckResult check(std::vector<core::Expr> assumptions) override;
    core::Model model() const override;
    std::vector<core::Expr> unsat_core() const override;
    core::Expr qe(core::Expr formula) override;
    std::unique_ptr<core::Solver> clone() const override;

  private:
    struct TrackedExpression {
      core::Expr original;
      ::z3::expr encoded;
    };

    Solver(core::Context &context, const Solver &src);

    void _assert_internal(const core::Expr &formula);
    ::z3::expr _make_tracking_label();
    void _invalidate_last_result();
    void _save_unsat_core(const std::vector<TrackedExpression> &assumptions);
    core::Expr _find_original(const ::z3::expr &encoded,
                              const std::vector<TrackedExpression> &assumptions) const;

    core::Context &_context;
    ::z3::context _z3_context;
    ::z3::solver _solver;

    bool _unsat_cores;
    unsigned _timeout_ms = 0;
    mutable std::optional<::z3::model> _last_model;
    std::optional<core::CheckResult> _last_result;
    std::optional<std::vector<core::Expr>> _last_unsat_core;
    std::vector<core::Expr> _assertions;
    std::vector<TrackedExpression> _tracked_assertions;
    std::vector<std::size_t> _scope_limits;
    std::unique_ptr<ExprEncoder> _encoder;
  };

} // namespace termface::solvers::z3
