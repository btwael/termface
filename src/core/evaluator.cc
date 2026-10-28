// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/evaluator.hh"

#include <limits>
#include <stdexcept>
#include <utility>

#include "termface/core/context.hh"

namespace termface::core {

  //*-- Evaluator
  Evaluator::Evaluator(Context &context, std::unordered_map<Expr, Value> values,
                       std::unordered_map<Sort, Universe> universes)
      : _context(context) {
    _scope.values.reserve(values.size());
    for(auto &[expr, value]: values) { _scope.values.emplace_back(std::move(expr), std::move(value)); }

    _universes.reserve(universes.size());
    for(auto &[sort, universe]: universes) { _universes.emplace_back(std::move(sort), std::move(universe)); }
  }

  Expr Evaluator::eval(const Expr &expr) {
    if(!expr) { throw std::invalid_argument("expression is null"); }
    return _eval(expr, _scope);
  }

  Expr Evaluator::_eval(const Expr &expr, const EvalScope &scope) {
    if(auto replacement = _lookup_value(expr, scope)) { return (*replacement)->expr(); }
    if(std::dynamic_pointer_cast<Literal>(expr) || std::dynamic_pointer_cast<Constant>(expr)) { return expr; }

    if(auto application = std::dynamic_pointer_cast<OpAppExpr>(expr)) {
      return _eval_operator_application(expr, *application, scope);
    }
    if(auto application = std::dynamic_pointer_cast<UFAppExpr>(expr)) {
      return _eval_function_application(expr, *application, scope);
    }
    if(auto quantified = std::dynamic_pointer_cast<QuantifiedExpr>(expr)) {
      return _eval_quantified(expr, *quantified, scope);
    }
    return expr;
  }

  Expr Evaluator::_eval_operator_application(const Expr &current, const OpAppExpr &expr, const EvalScope &scope) {
    bool changed = false;
    std::vector<Expr> arguments;
    arguments.reserve(expr.arguments().size());
    for(const auto &argument: expr.arguments()) {
      auto evaluated = _eval(argument, scope);
      if(evaluated != argument) { changed = true; }
      arguments.push_back(std::move(evaluated));
    }

    if(expr.$operator() == _context.Array.operators.select.get()) {
      auto literal = std::dynamic_pointer_cast<Literal>(arguments[0]);
      auto array = literal ? std::dynamic_pointer_cast<ArrayValue>(literal->value()) : nullptr;
      if(array && !arguments[1]->is_literal()) { return array->select(arguments[1]); }
    }
    if(!changed) { return current; }
    return std::make_shared<OpAppExpr>(expr.$operator(), std::move(arguments), _context);
  }

  Expr Evaluator::_eval_function_application(const Expr &current, const UFAppExpr &application,
                                             const EvalScope &scope) {
    auto evaluated_function = _eval(application.uf(), scope);
    bool changed = evaluated_function != application.uf();

    std::vector<Expr> evaluated_arguments;
    std::vector<Value> argument_values;

    bool all_arguments_are_values = true;

    for(const auto &argument: application.arguments()) {
      auto evaluated = _eval(argument, scope);
      if(evaluated != argument) { changed = true; }
      evaluated_arguments.push_back(evaluated);

      auto literal = std::dynamic_pointer_cast<Literal>(evaluated);
      if(!literal) {
        all_arguments_are_values = false;
      } else {
        argument_values.push_back(literal->value());
      }
    }

    auto function_literal = std::dynamic_pointer_cast<Literal>(evaluated_function);

    auto function_value =
            function_literal ? std::dynamic_pointer_cast<FunctionValue>(function_literal->value()) : nullptr;

    if(function_value) {
      // A lambda can leave a quantified formula even on concrete arguments.
      // Expression evaluation must retain that formula for a solver, rather than
      // require the literal result promised by the value-level apply() API.
      if(std::dynamic_pointer_cast<LambdaFunctionValue>(function_value)) {
        return function_value->instantiate(std::move(evaluated_arguments));
      }
      if(all_arguments_are_values) { return function_value->apply(std::move(argument_values))->expr(); }
      return function_value->instantiate(std::move(evaluated_arguments));
    }

    if(!changed) { return current; }
    return std::make_shared<UFAppExpr>(std::move(evaluated_function), std::move(evaluated_arguments), _context);
  }

  Expr Evaluator::_eval_quantified(const Expr &current, const QuantifiedExpr &expr, const EvalScope &scope) {
    std::vector<Expr> expandable;
    std::vector<std::vector<Value>> expansion_values;
    std::vector<Expr> remaining;
    expandable.reserve(expr.variables().size());
    remaining.reserve(expr.variables().size());

    for(const auto &variable: expr.variables()) {
      auto universe = _lookup_universe(variable->sort());
      auto values = universe ? _enumerate_universe(*universe) : std::nullopt;
      if(!values) {
        remaining.push_back(variable);
        continue;
      }
      expandable.push_back(variable);
      expansion_values.push_back(std::move(*values));
    }

    if(expandable.empty()) {
      auto quantified_scope = scope;
      quantified_scope.bound.insert(quantified_scope.bound.end(), expr.variables().begin(), expr.variables().end());

      auto formula = _eval(expr.formula(), quantified_scope);
      if(formula == expr.formula()) { return current; }
      return std::make_shared<QuantifiedExpr>(expr.quantifier(), expr.variables(), std::move(formula), _context);
    }

    std::size_t total = 1;
    for(const auto &values: expansion_values) {
      if(values.empty()) {
        return expr.quantifier() == Quantifier::forall ? _context.Bool.True() : _context.Bool.False();
      }
      if(total > std::numeric_limits<std::size_t>::max() / values.size()) {
        throw std::length_error("quantifier expansion is too large");
      }
      total *= values.size();
    }

    std::vector<std::size_t> strides(expansion_values.size(), 1);
    for(std::size_t i = 1; i < expansion_values.size(); i++) {
      strides.at(i) = strides.at(i - 1) * expansion_values.at(i - 1).size();
    }

    std::vector<Expr> formulas;
    formulas.reserve(total);
    for(std::size_t combination = 0; combination < total; combination++) {
      auto branch_scope = scope;
      branch_scope.values.reserve(branch_scope.values.size() + expandable.size());

      for(std::size_t dimension = 0; dimension < expandable.size(); dimension++) {
        const auto &values = expansion_values.at(dimension);
        auto index = (combination / strides.at(dimension)) % values.size();
        branch_scope.values.emplace_back(expandable.at(dimension), values.at(index));
      }
      branch_scope.bound.insert(branch_scope.bound.end(), remaining.begin(), remaining.end());

      auto formula = _eval(expr.formula(), branch_scope);
      if(!remaining.empty()) {
        formula = std::make_shared<QuantifiedExpr>(expr.quantifier(), remaining, std::move(formula), _context);
      }
      formulas.push_back(std::move(formula));
    }

    if(formulas.size() == 1) { return formulas.front(); }
    const auto &op = expr.quantifier() == Quantifier::forall ? _context.Bool.operators.And : _context.Bool.operators.Or;
    return std::make_shared<OpAppExpr>(op.get(), std::move(formulas), _context);
  }

  bool Evaluator::_is_bound(const Expr &expr, const EvalScope &scope) {
    if(!expr) { return false; }
    for(auto bound = scope.bound.rbegin(); bound != scope.bound.rend(); ++bound) {
      if(expr->sy_equals(*bound)) { return true; }
    }
    return false;
  }

  std::optional<Value> Evaluator::_lookup_value(const Expr &expr, const EvalScope &scope) {
    if(_is_bound(expr, scope)) { return std::nullopt; }
    for(auto entry = scope.values.rbegin(); entry != scope.values.rend(); ++entry) {
      if(expr->sy_equals(entry->first)) { return entry->second; }
    }
    return std::nullopt;
  }

  std::optional<Universe> Evaluator::_lookup_universe(const Sort &sort) const {
    if(!sort) { return std::nullopt; }
    for(const auto &[candidate, universe]: _universes) {
      if(candidate && sort->equals(candidate) && universe && universe->sort()->equals(sort)) { return universe; }
    }
    return std::nullopt;
  }

  std::optional<std::vector<Value>> Evaluator::_enumerate_universe(const Universe &universe) const {
    if(!universe) { return std::nullopt; }
    return universe->values();
  }

} // namespace termface::core
