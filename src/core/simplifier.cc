// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/simplifier.hh"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "termface/core/context.hh"
#include "termface/core/simplifiers/absorbing.hh"
#include "termface/core/simplifiers/associative.hh"
#include "termface/core/simplifiers/idempotent.hh"
#include "termface/core/simplifiers/involutive.hh"
#include "termface/core/simplifiers/ite_elimination.hh"
#include "termface/core/simplifiers/literal_folding.hh"
#include "termface/core/simplifiers/neutral.hh"
#include "termface/core/simplifiers/quantifier_merge.hh"
#include "termface/core/simplifiers/quantifier_unused.hh"

namespace termface::core {

  //*-- SimplificationRule
  SimplificationRule::~SimplificationRule() = default;

  std::unique_ptr<SimplificationRule> SimplificationRule::make(Context &context, Simplification simplification) {
    switch(simplification) {
      case Simplification::neutral_elements:
        return std::make_unique<NeutralElementSimplifier>(context);
      case Simplification::absorbing_elements:
        return std::make_unique<AbsorbingElementSimplifier>(context);
      case Simplification::idempotent:
        return std::make_unique<IdempotentSimplifier>(context);
      case Simplification::involutive:
        return std::make_unique<InvolutiveSimplifier>(context);
      case Simplification::associative_flatten:
        return std::make_unique<AssociativeSimplifier>(context);
      case Simplification::literal_folding:
        return std::make_unique<LiteralFoldingSimplifier>(context);
      case Simplification::ite_elimination:
        return std::make_unique<IteEliminationSimplifier>(context);
      case Simplification::quantifier_eliminate_unused:
        return std::make_unique<QuantifierUnusedSimplifier>(context);
      case Simplification::quantifier_merge_nested:
        return std::make_unique<QuantifierMergeSimplifier>(context);
    }
    throw std::logic_error("unknown simplification");
  }

  Simplifier::Simplifier(Context &context, const std::vector<Simplification> &simplifications) : _context(context) {
    std::vector<Simplification> enabled;
    enabled.reserve(simplifications.size());
    for(auto simplification: simplifications) {
      if(std::ranges::find(enabled, simplification) != enabled.end()) { continue; }
      enabled.push_back(simplification);
      _rules.push_back(SimplificationRule::make(_context, simplification));
    }
  }

  Expr Simplifier::simplify(const Expr &expr) {
    if(!expr) { throw std::invalid_argument("expression is null"); }
    _cache.clear();
    return _simplify(expr);
  }

  Expr Simplifier::_simplify(const Expr &expr) {
    auto cached = _cache.find(expr.get());
    if(cached != _cache.end()) { return cached->second; }

    Expr result;
    if(auto application = std::dynamic_pointer_cast<OpAppExpr>(expr)) {
      result = _simplify_operator_application(application);
    } else if(auto application = std::dynamic_pointer_cast<UFAppExpr>(expr)) {
      result = _simplify_function_application(application);
    } else if(auto quantified = std::dynamic_pointer_cast<QuantifiedExpr>(expr)) {
      result = _simplify_quantified(quantified);
    } else {
      result = _apply_rules(expr);
    }

    _cache.emplace(expr.get(), result);
    return result;
  }

  Expr Simplifier::_simplify_operator_application(const std::shared_ptr<OpAppExpr> &expr) {
    bool changed = false;
    std::vector<Expr> arguments;
    arguments.reserve(expr->arguments().size());
    for(const auto &argument: expr->arguments()) {
      auto simplified = _simplify(argument);
      if(simplified != argument) { changed = true; }
      arguments.push_back(std::move(simplified));
    }

    Expr current = changed ? std::make_shared<OpAppExpr>(expr->$operator(), std::move(arguments), _context) : expr;
    return _apply_rules(std::move(current));
  }

  Expr Simplifier::_simplify_function_application(const std::shared_ptr<UFAppExpr> &expr) {
    auto function = _simplify(expr->uf());
    bool changed = function != expr->uf();
    std::vector<Expr> arguments;
    arguments.reserve(expr->arguments().size());
    for(const auto &argument: expr->arguments()) {
      auto simplified = _simplify(argument);
      if(simplified != argument) { changed = true; }
      arguments.push_back(std::move(simplified));
    }

    Expr current = changed ? std::make_shared<UFAppExpr>(std::move(function), std::move(arguments), _context) : expr;
    return _apply_rules(std::move(current));
  }

  Expr Simplifier::_simplify_quantified(const std::shared_ptr<QuantifiedExpr> &expr) {
    bool changed = false;
    std::vector<Expr> variables;
    variables.reserve(expr->variables().size());
    for(const auto &variable: expr->variables()) {
      auto simplified = _simplify(variable);
      if(simplified != variable) { changed = true; }
      variables.push_back(std::move(simplified));
    }
    auto formula = _simplify(expr->formula());
    if(formula != expr->formula()) { changed = true; }

    Expr current = changed ? std::make_shared<QuantifiedExpr>(expr->quantifier(), std::move(variables),
                                                              std::move(formula), _context)
                           : expr;
    return _apply_rules(std::move(current));
  }

  Expr Simplifier::_apply_rules(Expr current) const {
    for(const auto &rule: _rules) { current = rule->apply(current); }
    return current;
  }

} // namespace termface::core
