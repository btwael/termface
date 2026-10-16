// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/simplifiers/ite_elimination.hh"

#include <utility>

#include "termface/core/context.hh"

namespace termface::core {

  //*-- IteEliminationSimplifier
  Expr IteEliminationSimplifier::apply(const Expr &expr) const {
    // TODO: this only work for bool result typed ite elimination (generalize)
    auto application = std::dynamic_pointer_cast<OpAppExpr>(expr);
    if(!application || application->$operator() != _context.Bool.operators.ite.get()) { return expr; }

    const auto &arguments = application->arguments();
    if(arguments.size() != 3) { return expr; }
    const auto &condition = arguments.at(0);
    const auto &then_case = arguments.at(1);
    const auto &else_case = arguments.at(2);

    if(then_case->sy_equals(else_case)) { return then_case; }
    if(auto literal = std::dynamic_pointer_cast<Literal>(condition)) {
      if(_context.Bool.value(true)->equals(literal->value())) { return then_case; }
      if(_context.Bool.value(false)->equals(literal->value())) { return else_case; }
    }
    if(!then_case->sort()->equals(_context.Bool.sort())) { return expr; }

    auto left = std::make_shared<OpAppExpr>(_context.Bool.operators.And.get(), std::vector<Expr>{condition, then_case},
                                            _context);
    auto negated =
            std::make_shared<OpAppExpr>(_context.Bool.operators.Not.get(), std::vector<Expr>{condition}, _context);
    auto right = std::make_shared<OpAppExpr>(_context.Bool.operators.And.get(), std::vector<Expr>{negated, else_case},
                                             _context);
    return std::make_shared<OpAppExpr>(_context.Bool.operators.Or.get(), std::vector<Expr>{left, right}, _context);
  }

} // namespace termface::core
