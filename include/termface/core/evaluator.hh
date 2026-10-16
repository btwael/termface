// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>
#include "termface/core/expr.hh"
#include "termface/core/universe.hh"

namespace termface::core {

  class Context;

  //*-- Evaluator
  class Evaluator {
  public:
    Evaluator(Context &context, std::unordered_map<Expr, Value> values, std::unordered_map<Sort, Universe> universes);

    //*- methods

    Expr eval(const Expr &expr);

  private:
    struct EvalScope {
      std::vector<std::pair<Expr, Value>> values;
      std::vector<Expr> bound;
    };

    Expr _eval(const Expr &expr, const EvalScope &scope);
    Expr _eval_operator_application(const Expr &current, const OpAppExpr &expr, const EvalScope &scope);
    Expr _eval_function_application(const Expr &current, const UFAppExpr &expr, const EvalScope &scope);
    Expr _eval_quantified(const Expr &current, const QuantifiedExpr &expr, const EvalScope &scope);

    static bool _is_bound(const Expr &expr, const EvalScope &scope);
    static std::optional<Value> _lookup_value(const Expr &expr, const EvalScope &scope);
    std::optional<Universe> _lookup_universe(const Sort &sort) const;
    std::optional<std::vector<Value>> _enumerate_universe(const Universe &universe) const;

    Context &_context;
    EvalScope _scope;
    std::vector<std::pair<Sort, Universe>> _universes;
  };

} // namespace termface::core
