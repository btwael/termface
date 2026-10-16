// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "termface/core/sort.hh"
#include "termface/core/value.hh"

namespace termface::core {

  class Context;

  //*-- Function
  class Function {
  public:
    Function(std::string name, Context &context) : _context(context), _name(std::move(name)) {}

    virtual ~Function();

    //*- getters

    Context &context() const { return _context; }

    const std::string &name() const { return _name; }

    virtual bool is_operator() const;

    virtual bool is_uninterpreted() const;

    //*- methods

    virtual bool accepts(std::vector<Sort> domain) const = 0;

    virtual Sort range(std::vector<Sort> domain) const = 0;

  private:
    std::string _name;
    Context &_context;
  };

  //*-- Associativity
  enum class Associativity { none, both, left, right };

  //*-- OperatorEvaluator
  using OperatorEvaluator = std::function<std::optional<Value>(const std::vector<Value> &)>;

  //*-- DomainRule
  class DomainRule {
  public:
    virtual ~DomainRule();

    //*- methods

    virtual bool accepts(const std::vector<Sort> &domain) const = 0;
  };

  //*-- FixedDomain
  class FixedDomain: public DomainRule {
  public:
    explicit FixedDomain(std::vector<Sort> domain) : _domain(std::move(domain)) {}

    ~FixedDomain() override;

    //*- methods

    bool accepts(const std::vector<Sort> &domain) const override;

  private:
    std::vector<Sort> _domain;
  };

  //*-- LambdaDomain
  class LambdaDomain: public DomainRule {
  public:
    explicit LambdaDomain(std::function<bool(const std::vector<Sort> &)> predicate)
        : _predicate(std::move(predicate)) {}

    ~LambdaDomain() override;

    //*- methods

    bool accepts(const std::vector<Sort> &domain) const override;

  private:
    std::function<bool(const std::vector<Sort> &)> _predicate;
  };

  //*-- RangeRule
  class RangeRule {
  public:
    virtual ~RangeRule();

    //*- methods

    virtual Sort resolve(const std::vector<Sort> &domain) const = 0;
  };

  //*-- FixedRange
  class FixedRange: public RangeRule {
  public:
    explicit FixedRange(Sort range) : _range(std::move(range)) {}

    ~FixedRange() override;

    //*- methods

    Sort resolve(const std::vector<Sort> &domain) const override;

  private:
    Sort _range;
  };

  //*-- LambdaRange
  class LambdaRange: public RangeRule {
  public:
    explicit LambdaRange(std::function<Sort(const std::vector<Sort> &)> resolver) : _resolver(std::move(resolver)) {}

    ~LambdaRange() override;

    //*- methods

    Sort resolve(const std::vector<Sort> &domain) const override;

  private:
    std::function<Sort(const std::vector<Sort> &)> _resolver;
  };

  //*-- Operator
  class Operator: public Function {
  public:
    Operator(std::string name, Context &context, std::unique_ptr<DomainRule> domain_rule,
             std::unique_ptr<RangeRule> range_rule)
        : Function(std::move(name), context), _domain_rule(std::move(domain_rule)), _range_rule(std::move(range_rule)),
          _associativity(Associativity::none), _commutative(false), _involutive(false), _idempotent(false),
          _left_neutral(std::nullopt), _right_neutral(std::nullopt), _absorbing(std::nullopt), _chainable(false),
          _pairwise(false), _singleton_identity(false) {}

    ~Operator() override;

    //*- getters

    Associativity associativity() const { return _associativity; }

    bool commutative() const { return _commutative; }

    bool involutive() const { return _involutive; }

    bool idempotent() const { return _idempotent; }

    const std::optional<Value> &left_neutral() const { return _left_neutral; }

    const std::optional<Value> &right_neutral() const { return _right_neutral; }

    const std::optional<Value> &absorbing() const { return _absorbing; }

    bool chainable() const { return _chainable; }

    bool pairwise() const { return _pairwise; }

    bool singleton_identity() const { return _singleton_identity; }

    bool has_evaluator() const { return static_cast<bool>(_evaluator); }

    bool is_operator() const override;

    //*- methods

    std::optional<Value> evaluate(const std::vector<Value> &arguments) const {
      if(!_evaluator) { return std::nullopt; }
      return _evaluator(arguments);
    }

    bool accepts(std::vector<Sort> domain) const override;

    Sort range(std::vector<Sort> domain) const override;

  private:
    friend class OperatorBuilder;

    std::unique_ptr<DomainRule> _domain_rule;
    std::unique_ptr<RangeRule> _range_rule;

    Associativity _associativity;

    bool _commutative;
    bool _involutive;
    bool _idempotent;

    std::optional<Value> _left_neutral;
    std::optional<Value> _right_neutral;
    std::optional<Value> _absorbing;

    bool _chainable;
    bool _pairwise;
    bool _singleton_identity;

    OperatorEvaluator _evaluator;
  };

  //*-- OperatorBuilder
  class OperatorBuilder {
  public:
    explicit OperatorBuilder(Context &context);

    //*- setters

    OperatorBuilder &domain(std::vector<Sort> domain);

    OperatorBuilder &lambda_domain(std::function<bool(const std::vector<Sort> &)> predicate);

    OperatorBuilder &range(Sort range);

    OperatorBuilder &range_from_domain(std::function<Sort(const std::vector<Sort> &)> resolver);

    OperatorBuilder &associativity(Associativity associativity);

    OperatorBuilder &commutative(bool commutative = true);

    OperatorBuilder &involutive(bool involutive = true);

    OperatorBuilder &idempotent(bool idempotent = true);

    OperatorBuilder &left_neutral(Value value);

    OperatorBuilder &right_neutral(Value value);

    OperatorBuilder &absorbing(Value value);

    OperatorBuilder &chainable(bool chainable = true);

    OperatorBuilder &pairwise(bool pairwise = true);

    /// A valid singleton application denotes its only operand.
    OperatorBuilder &singleton_identity(bool singleton_identity = true);

    OperatorBuilder &evaluate(OperatorEvaluator evaluator);

    //*- methods

    std::shared_ptr<Operator> build(std::string name);

  private:
    Context &_context;

    std::unique_ptr<DomainRule> _domain_rule;
    std::unique_ptr<RangeRule> _range_rule;

    Associativity _associativity;

    bool _commutative;
    bool _involutive;
    bool _idempotent;

    std::optional<Value> _left_neutral;
    std::optional<Value> _right_neutral;
    std::optional<Value> _absorbing;

    bool _chainable;
    bool _pairwise;
    bool _singleton_identity;

    OperatorEvaluator _evaluator;
  };

} // namespace termface::core
