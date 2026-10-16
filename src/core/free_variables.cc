// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/context.hh"

#include <algorithm>
#include <stdexcept>

namespace termface::core {

  namespace {

    bool _contains(const std::vector<Expr> &expressions, const Expr &target) {
      return std::ranges::any_of(expressions,
                                 [&target](const Expr &expression) { return target->sy_equals(expression); });
    }

    void _collect_free_variables(const Expr &expr, std::vector<Expr> &bound, std::vector<Expr> &result) {
      if(std::dynamic_pointer_cast<Literal>(expr)) { return; }

      if(std::dynamic_pointer_cast<Constant>(expr)) {
        if(!_contains(bound, expr) && !_contains(result, expr)) { result.push_back(expr); }
        return;
      }

      if(auto application = std::dynamic_pointer_cast<UFAppExpr>(expr)) {
        _collect_free_variables(application->uf(), bound, result);
        for(const auto &argument: application->arguments()) { _collect_free_variables(argument, bound, result); }
        return;
      }

      if(auto application = std::dynamic_pointer_cast<OpAppExpr>(expr)) {
        for(const auto &argument: application->arguments()) { _collect_free_variables(argument, bound, result); }
        return;
      }

      if(auto quantified = std::dynamic_pointer_cast<QuantifiedExpr>(expr)) {
        auto bound_size = bound.size();
        bound.insert(bound.end(), quantified->variables().begin(), quantified->variables().end());
        _collect_free_variables(quantified->formula(), bound, result);
        bound.resize(bound_size);
        return;
      }

      throw std::logic_error("unsupported expression during free-variable collection");
    }

  } // namespace

  std::vector<Expr> Context::free_variables(const Expr &expr) const {
    if(!expr) { throw std::invalid_argument("expression is null"); }

    std::vector<Expr> bound;
    std::vector<Expr> result;
    _collect_free_variables(expr, bound, result);
    return result;
  }

} // namespace termface::core
