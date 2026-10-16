// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/expr.hh"

#include <algorithm>
#include "termface/core/context.hh"
#include "termface/core/visitor.hh"

namespace termface::core {

  //*-- Expr
  ExprR::~ExprR() = default;

  bool ExprR::is_application() const { return false; }
  bool ExprR::is_constant() const { return false; }
  bool ExprR::is_literal() const { return false; }
  bool ExprR::is_quantified() const { return false; }

  //*-- AppExpr
  AppExpr::~AppExpr() = default;

  bool AppExpr::is_op_app() const { return false; }
  bool AppExpr::is_uf_app() const { return false; }
  bool AppExpr::is_application() const { return true; }

  void AppExpr::accept(ExprVisitor &visitor) const { visitor.visit(*this); }

  //*-- OpAppExpr
  OpAppExpr::OpAppExpr(const Operator *$operator, std::vector<Expr> arguments, Context &context)
      : AppExpr(std::move(arguments), context), _operator($operator) {
    // Expressions are immutable. Compute the sort once, including for shared subexpressions.
    std::vector<Sort> sorts(this->arguments().size());
    std::ranges::transform(this->arguments(), sorts.begin(), [](auto &x) { return x->sort(); });
    _sort = _operator->range(sorts);
  }

  OpAppExpr::~OpAppExpr() = default;

  bool OpAppExpr::is_op_app() const { return true; }

  Sort OpAppExpr::sort() const { return _sort; }

  bool OpAppExpr::sy_equals(const termface::core::Expr &other) const {
    if(this == other.get()) { return true; }

    if(!other) { return false; }
    if(!other->is_application()) { return false; }
    auto as_a = std::dynamic_pointer_cast<AppExpr>(other);

    if(!as_a->is_op_app()) { return false; }
    auto as_rela = std::dynamic_pointer_cast<OpAppExpr>(other);

    if(this->$operator() != as_rela->$operator()) { return false; }

    if(this->arguments().size() != as_rela->arguments().size()) { return false; }
    for(std::size_t i = 0, lengthi = this->arguments().size(); i < lengthi; i++) {
      if(!this->arguments().at(i)->sy_equals(as_rela->arguments().at(i))) { return false; }
    }

    return true;
  }

  void OpAppExpr::accept(ExprVisitor &visitor) const { visitor.visit(*this); }

  //*-- UFAppExpr
  UFAppExpr::~UFAppExpr() = default;

  bool UFAppExpr::is_uf_app() const { return true; }

  Sort UFAppExpr::sort() const {
    auto uf_sort = std::dynamic_pointer_cast<UFSort>(_uf->sort());
    return uf_sort->range();
  }

  bool UFAppExpr::sy_equals(const termface::core::Expr &other) const {
    if(this == other.get()) { return true; }

    if(!other) { return false; }
    if(!other->is_application()) { return false; }
    auto as_a = std::dynamic_pointer_cast<AppExpr>(other);

    if(!as_a->is_uf_app()) { return false; }
    auto as_u = std::dynamic_pointer_cast<UFAppExpr>(other);

    if(!this->uf()->sy_equals(as_u->uf())) { return false; }

    if(this->arguments().size() != as_u->arguments().size()) { return false; }
    for(std::size_t i = 0, lengthi = this->arguments().size(); i < lengthi; i++) {
      if(!this->arguments().at(i)->sy_equals(as_u->arguments().at(i))) { return false; }
    }

    return true;
  }

  void UFAppExpr::accept(ExprVisitor &visitor) const { visitor.visit(*this); }

  //*-- Constant
  Constant::~Constant() = default;

  bool Constant::is_constant() const { return true; }
  Sort Constant::sort() const { return _sort; }

  bool Constant::sy_equals(const Expr &other) const {
    if(this == other.get()) { return true; }

    if(!other) { return false; }
    if(!other->is_constant()) { return false; }
    if(&this->context() != &other->context()) { return false; }
    auto as_c = std::dynamic_pointer_cast<Constant>(other);

    return this->name() == as_c->name() && this->sort()->equals(as_c->sort());
  };

  void Constant::accept(ExprVisitor &visitor) const { visitor.visit(*this); }

  //*-- Literal
  Literal::~Literal() = default;

  bool Literal::is_literal() const { return true; }

  Sort Literal::sort() const { return _value->sort(); }

  bool Literal::sy_equals(const Expr &other) const {
    if(this == other.get()) { return true; }

    if(!other) { return false; }
    if(!other->is_literal()) { return false; }
    auto as_l = std::dynamic_pointer_cast<Literal>(other);

    return this->value()->equals(as_l->_value);
  }

  void Literal::accept(ExprVisitor &visitor) const { visitor.visit(*this); }

  //*-- QuantifiedExpr
  QuantifiedExpr::~QuantifiedExpr() = default;

  bool QuantifiedExpr::is_quantified() const { return true; }

  Sort QuantifiedExpr::sort() const { return this->context().Bool.sort(); }

  bool QuantifiedExpr::sy_equals(const Expr &other) const {
    if(this == other.get()) { return true; }

    if(!other) { return false; }
    if(!other->is_quantified()) { return false; }
    auto as_qe = std::dynamic_pointer_cast<QuantifiedExpr>(other);

    if(this->quantifier() != as_qe->quantifier()) { return false; }

    if(this->variables().size() != as_qe->variables().size()) { return false; }
    for(std::size_t i = 0, lengthi = this->variables().size(); i < lengthi; i++) {
      if(!this->variables().at(i)->sy_equals(as_qe->variables().at(i))) { return false; }
    }

    return this->formula()->sy_equals(as_qe->formula());
  }

  void QuantifiedExpr::accept(ExprVisitor &visitor) const { visitor.visit(*this); }

} // namespace termface::core
