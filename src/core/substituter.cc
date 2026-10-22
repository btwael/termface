// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/substituter.hh"

#include <stdexcept>
#include "termface/core/context.hh"

namespace termface::core {

  //*-- Substituter
  Expr Substituter::substitute(const Expr &expr) {
    if(!expr) { throw std::invalid_argument("expression is null"); }
    _result.reset();
    _expr_stack.clear();
    _bindings.clear();
    return _substitute(expr);
  }

  Expr Substituter::_substitute(const Expr &expr) {
    if(auto replacement = _lookup(expr)) { return *replacement; } // TODO: this may be expensive

    _expr_stack.push_back(expr);
    _result.reset();
    expr->accept(*this);
    _expr_stack.pop_back();

    if(!_result) { throw std::logic_error("substitution failed to produce a result"); }
    return *_result;
  }

  std::optional<Expr> Substituter::_lookup(const Expr &expr) const {
    if(_mode == SubstitutionMode::free_constants) {
      // A binder shadows substitutions for that exact variable, not same-named variables.
      for(auto binding = _bindings.rbegin(); binding != _bindings.rend(); ++binding) {
        if(binding->first == expr) { return binding->second; }
      }
      if(auto replacement = _substitutions.find(expr); replacement != _substitutions.end()) {
        return replacement->second;
      }
      return std::nullopt;
    }
    for(const auto &[from, to]: _substitutions) {
      if(expr->sy_equals(from)) { return to; }
    }
    return std::nullopt;
  }

  std::vector<Expr> Substituter::_substitute_args(const std::vector<Expr> &args, bool &changed) {
    std::vector<Expr> lowered;
    lowered.reserve(args.size());
    for(const auto &arg: args) {
      auto substituted = _substitute(arg);
      if(substituted != arg) { changed = true; }
      lowered.push_back(std::move(substituted));
    }
    return lowered;
  }

  void Substituter::visit(const OpAppExpr &expr) {
    bool changed = false;
    auto args = _substitute_args(expr.arguments(), changed);
    if(!changed) {
      _result = _current_expr();
      return;
    }
    _result = std::make_shared<OpAppExpr>(expr.$operator(), std::move(args), _context);
  }

  void Substituter::visit(const UFAppExpr &expr) {
    bool changed = false;
    auto uf = _substitute(expr.uf());
    if(uf != expr.uf()) { changed = true; }
    auto args = _substitute_args(expr.arguments(), changed);
    if(!changed) {
      _result = _current_expr();
      return;
    }
    _result = std::make_shared<UFAppExpr>(std::move(uf), std::move(args), _context);
  }

  void Substituter::visit(const QuantifiedExpr &expr) {
    if(_mode == SubstitutionMode::free_constants) {
      auto scope = _bindings.size();
      std::vector<Expr> variables;
      variables.reserve(expr.variables().size());
      // Freshening keeps replacement expressions free even when an argument contains
      // the very same variable object as a binder in the function body.
      for(const auto &variable: expr.variables()) {
        auto name = std::static_pointer_cast<Constant>(variable)->name();
        auto fresh = _context.fresh_constant(std::move(name), variable->sort());
        _bindings.emplace_back(variable, fresh);
        variables.push_back(std::move(fresh));
      }
      auto formula = _substitute(expr.formula());
      _bindings.resize(scope);
      _result = std::make_shared<QuantifiedExpr>(expr.quantifier(), std::move(variables), std::move(formula), _context);
      return;
    }
    // Syntactic rewriting also replaces binders, allowing explicit variable renaming.
    bool changed = false;

    std::vector<Expr> variables;
    variables.reserve(expr.variables().size());
    for(const auto &var: expr.variables()) {
      auto lowered = _substitute(var);
      if(lowered != var) { changed = true; }
      variables.push_back(std::move(lowered));
    }

    auto formula = _substitute(expr.formula());
    if(formula != expr.formula()) { changed = true; }

    if(!changed) {
      _result = _current_expr();
      return;
    }

    _result = std::make_shared<QuantifiedExpr>(expr.quantifier(), std::move(variables), std::move(formula), _context);
  }

  void Substituter::visit(const ExprR &) { _result = _current_expr(); }

} // namespace termface::core
