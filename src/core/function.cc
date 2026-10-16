// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/function.hh"

#include <stdexcept>

namespace termface::core {

  //*-- Function
  Function::~Function() = default;

  bool Function::is_operator() const { return false; }

  bool Function::is_uninterpreted() const { return false; }

  //*-- DomainRule
  DomainRule::~DomainRule() = default;

  //*-- FixedDomain
  FixedDomain::~FixedDomain() = default;

  bool FixedDomain::accepts(const std::vector<Sort> &domain) const {
    if(domain.size() != _domain.size()) { return false; }
    for(std::size_t i = 0, lengthi = domain.size(); i < lengthi; i++) {
      if(!_domain.at(i)->equals(domain.at(i))) { return false; }
    }
    return true;
  }

  //*-- LambdaDomain
  LambdaDomain::~LambdaDomain() = default;

  bool LambdaDomain::accepts(const std::vector<Sort> &domain) const { return _predicate(domain); }

  //*-- RangeRule
  RangeRule::~RangeRule() = default;

  //*-- FixedRange
  FixedRange::~FixedRange() = default;

  Sort FixedRange::resolve(const std::vector<Sort> &domain) const {
    (void) domain;
    return _range;
  }

  //*-- LambdaRange
  LambdaRange::~LambdaRange() = default;

  Sort LambdaRange::resolve(const std::vector<Sort> &domain) const { return _resolver(domain); }

  //*-- Operator
  Operator::~Operator() = default;

  bool Operator::is_operator() const { return true; }

  bool Operator::accepts(std::vector<Sort> domain) const { return _domain_rule->accepts(domain); }

  Sort Operator::range(std::vector<Sort> domain) const { return _range_rule->resolve(domain); }

  //*-- OperatorBuilder
  OperatorBuilder::OperatorBuilder(Context &context) : _context(context) {
    _associativity = Associativity::none;

    _commutative = false;
    _involutive = false;
    _idempotent = false;

    _left_neutral = std::nullopt;
    _right_neutral = std::nullopt;
    _absorbing = std::nullopt;

    _chainable = false;
    _pairwise = false;
    _singleton_identity = false;

    _evaluator = {};
  }

  OperatorBuilder &OperatorBuilder::domain(std::vector<Sort> domain) {
    _domain_rule = std::make_unique<FixedDomain>(std::move(domain));
    return *this;
  }

  OperatorBuilder &OperatorBuilder::lambda_domain(std::function<bool(const std::vector<Sort> &)> predicate) {
    _domain_rule = std::make_unique<LambdaDomain>(std::move(predicate));
    return *this;
  }

  OperatorBuilder &OperatorBuilder::range(Sort range) {
    _range_rule = std::make_unique<FixedRange>(std::move(range));
    return *this;
  }

  OperatorBuilder &OperatorBuilder::range_from_domain(std::function<Sort(const std::vector<Sort> &)> resolver) {
    _range_rule = std::make_unique<LambdaRange>(std::move(resolver));
    return *this;
  }

  OperatorBuilder &OperatorBuilder::associativity(Associativity associativity) {
    _associativity = associativity;
    return *this;
  }

  OperatorBuilder &OperatorBuilder::commutative(bool commutative) {
    _commutative = commutative;
    return *this;
  }

  OperatorBuilder &OperatorBuilder::involutive(bool involutive) {
    _involutive = involutive;
    return *this;
  }

  OperatorBuilder &OperatorBuilder::idempotent(bool idempotent) {
    _idempotent = idempotent;
    return *this;
  }

  OperatorBuilder &OperatorBuilder::left_neutral(Value value) {
    _left_neutral = std::move(value);
    return *this;
  }

  OperatorBuilder &OperatorBuilder::right_neutral(Value value) {
    _right_neutral = std::move(value);
    return *this;
  }

  OperatorBuilder &OperatorBuilder::absorbing(Value value) {
    _absorbing = std::move(value);
    return *this;
  }

  OperatorBuilder &OperatorBuilder::chainable(bool chainable) {
    _chainable = chainable;
    return *this;
  }

  OperatorBuilder &OperatorBuilder::pairwise(bool pairwise) {
    _pairwise = pairwise;
    return *this;
  }

  OperatorBuilder &OperatorBuilder::singleton_identity(bool singleton_identity) {
    _singleton_identity = singleton_identity;
    return *this;
  }

  OperatorBuilder &OperatorBuilder::evaluate(OperatorEvaluator evaluator) {
    _evaluator = std::move(evaluator);
    return *this;
  }

  std::shared_ptr<Operator> OperatorBuilder::build(std::string name) {
    if(!_domain_rule) { throw std::logic_error("operator domain rule not set"); }
    if(!_range_rule) { throw std::logic_error("operator range rule not set"); }
    if(_pairwise && _singleton_identity) {
      throw std::logic_error("an operator cannot be pairwise and have a singleton identity");
    }

    auto op = std::make_shared<Operator>(std::move(name), _context, std::move(_domain_rule), std::move(_range_rule));
    op->_associativity = _associativity;
    op->_commutative = _commutative;
    op->_involutive = _involutive;
    op->_idempotent = _idempotent;
    op->_left_neutral = _left_neutral;
    op->_right_neutral = _right_neutral;
    op->_absorbing = _absorbing;
    op->_chainable = _chainable;
    op->_pairwise = _pairwise;
    op->_singleton_identity = _singleton_identity;
    op->_evaluator = std::move(_evaluator);
    return op;
  }

} // namespace termface::core
