// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/simplifiers/neutral.hh"

#include <algorithm>
#include <utility>

namespace termface::core {

  Expr NeutralElementSimplifier::apply(const Expr &expr) const {
    auto application = std::dynamic_pointer_cast<OpAppExpr>(expr);
    if(!application) { return expr; }

    const auto &op = *application->$operator();
    if(!op.left_neutral() && !op.right_neutral()) { return expr; }

    std::vector<Value> neutrals;
    if(op.left_neutral()) { neutrals.push_back(*op.left_neutral()); }
    if(op.right_neutral()) { neutrals.push_back(*op.right_neutral()); }

    auto is_neutral = [&neutrals](const Expr &argument) {
      auto literal = std::dynamic_pointer_cast<Literal>(argument);
      if(!literal) { return false; }
      return std::ranges::any_of(neutrals,
                                 [&literal](const Value &neutral) { return neutral->equals(literal->value()); });
    };

    const auto &arguments = application->arguments();
    std::vector<Expr> kept;
    kept.reserve(arguments.size());
    bool changed = false;

    for(std::size_t i = 0; i < arguments.size(); i++) {
      bool removable = op.associativity() != Associativity::none || op.commutative() || (op.left_neutral() && i == 0) ||
                       (op.right_neutral() && i + 1 == arguments.size());
      if(removable && is_neutral(arguments.at(i))) {
        changed = true;
      } else {
        kept.push_back(arguments.at(i));
      }
    }

    if(!changed) { return expr; }
    if(kept.empty()) { return neutrals.front()->expr(); }
    if(kept.size() == 1) { return kept.front(); }
    return std::make_shared<OpAppExpr>(application->$operator(), std::move(kept), _context);
  }

} // namespace termface::core
