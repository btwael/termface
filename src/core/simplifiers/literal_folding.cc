// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/simplifiers/literal_folding.hh"

#include <algorithm>
#include <utility>

namespace termface::core {

  Expr LiteralFoldingSimplifier::apply(const Expr &expr) const {
    auto application = std::dynamic_pointer_cast<OpAppExpr>(expr);
    if(!application) { return expr; }

    const auto *op = application->$operator();
    if(!op->has_evaluator()) { return expr; }

    std::vector<Value> literals;
    std::vector<Expr> non_literals;
    literals.reserve(application->arguments().size());
    non_literals.reserve(application->arguments().size());
    for(const auto &argument: application->arguments()) {
      if(auto literal = std::dynamic_pointer_cast<Literal>(argument)) {
        literals.push_back(literal->value());
      } else {
        non_literals.push_back(argument);
      }
    }

    if(literals.empty()) { return expr; }
    if(non_literals.empty()) {
      auto evaluated = op->evaluate(literals);
      return evaluated ? (*evaluated)->expr() : expr;
    }

    if(literals.size() < 2 || !op->commutative() || op->associativity() == Associativity::none) { return expr; }

    std::vector<Sort> domain;
    domain.reserve(application->arguments().size());
    for(const auto &argument: application->arguments()) { domain.push_back(argument->sort()); }
    bool uniform = std::ranges::all_of(domain, [&domain](const Sort &sort) { return sort->equals(domain.front()); });
    if(!uniform || !op->range(domain)->equals(domain.front())) { return expr; }

    auto evaluated = op->evaluate(literals);
    if(!evaluated) { return expr; }
    const auto &folded = *evaluated;

    if(op->absorbing() && (*op->absorbing())->equals(folded)) { return folded->expr(); }

    bool neutral = (op->left_neutral() && (*op->left_neutral())->equals(folded)) ||
                   (op->right_neutral() && (*op->right_neutral())->equals(folded));

    std::vector<Expr> arguments;
    arguments.reserve(non_literals.size() + 1);
    if(!neutral) { arguments.push_back(folded->expr()); }
    arguments.insert(arguments.end(), non_literals.begin(), non_literals.end());

    if(arguments.empty()) { return folded->expr(); }
    if(arguments.size() == 1) { return arguments.front(); }
    return std::make_shared<OpAppExpr>(op, std::move(arguments), _context);
  }

} // namespace termface::core
