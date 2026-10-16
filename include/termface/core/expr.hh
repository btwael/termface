// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "termface/core/function.hh"
#include "termface/core/sort.hh"
#include "termface/core/value.hh"

namespace termface::core {

  class ExprVisitor;

  //*-- Expr
  class ExprR;

  using Expr = std::shared_ptr<ExprR>;

  class ExprR {
  public:
    explicit ExprR(Context &context) : _context(context) {}

    virtual ~ExprR();

    //*- getters

    Context &context() const { return _context; }

    /// Checks whether this is expression is an application of a function, predicate or operator.
    virtual bool is_application() const;

    /// Checks whether this is a constant (variable).
    virtual bool is_constant() const;

    /// Checks whether this is a literal expression.
    virtual bool is_literal() const;

    /// Checks whether this is a quantified expression.
    virtual bool is_quantified() const;

    /// Return the sort of this expression.
    virtual Sort sort() const = 0;

    //*- methods

    /// Checks the syntactic equality with `other`.
    virtual bool sy_equals(const Expr &other) const = 0;

    virtual void accept(ExprVisitor &visitor) const = 0;

  private:
    Context &_context;
  };

  //*-- AppExpr
  class AppExpr: public ExprR {
  public:
    AppExpr(std::vector<Expr> arguments, Context &context) : ExprR(context), _arguments(std::move(arguments)) {}

    ~AppExpr() override;

    //*- getters

    const std::vector<Expr> &arguments() const { return _arguments; }

    virtual bool is_op_app() const;

    virtual bool is_uf_app() const;

    bool is_application() const override;

    void accept(ExprVisitor &visitor) const override;

  private:
    std::vector<Expr> _arguments;
  };

  //*-- OpAppExpr
  class OpAppExpr: public AppExpr {
  public:
    OpAppExpr(const Operator *$operator, std::vector<Expr> arguments, Context &context);

    ~OpAppExpr() override;

    //*- getters

    const Operator *$operator() const { return _operator; }

    bool is_op_app() const override;
    Sort sort() const override;

    //*- methods

    bool sy_equals(const Expr &other) const override;

    void accept(ExprVisitor &visitor) const override;

  private:
    const Operator *_operator;
    Sort _sort;
  };

  //*-- UFAppExpr
  class UFAppExpr: public AppExpr {
  public:
    UFAppExpr(Expr uf, std::vector<Expr> arguments, Context &context)
        : AppExpr(std::move(arguments), context), _uf(std::move(uf)) {}

    ~UFAppExpr() override;

    //*- getters

    const Expr &uf() const { return _uf; }

    bool is_uf_app() const override;
    Sort sort() const override;

    //*- methods

    bool sy_equals(const Expr &other) const override;

    void accept(ExprVisitor &visitor) const override;

  private:
    Expr _uf;
    std::vector<Expr> _arguments;
  };

  //*-- Constant
  class Constant: public ExprR {
  public:
    Constant(std::string name, Sort sort, Context &context)
        : ExprR(context), _name(std::move(name)), _sort(std::move(sort)) {}

    ~Constant() override;

    //*- getters

    const std::string &name() const { return _name; }

    bool is_constant() const override;
    Sort sort() const override;

    //*- methods

    bool sy_equals(const Expr &other) const override;

    void accept(ExprVisitor &visitor) const override;

  private:
    std::string _name;
    Sort _sort;
  };

  //*-- Literal
  class Literal: public ExprR {
  public:
    Literal(Value value, Context &context) : ExprR(context), _value(std::move(value)) {}

    ~Literal() override;

    //*- getters

    const Value &value() const { return _value; }

    bool is_bool() const { return _value->is_bool(); }

    bool is_int() const { return _value->is_int(); }

    bool is_literal() const override;
    Sort sort() const override;

    //*- methods

    bool sy_equals(const Expr &other) const override;

    void accept(ExprVisitor &visitor) const override;

  private:
    Value _value;
  };

  //*-- QuantifiedExpr
  enum class Quantifier { exists, forall };

  class QuantifiedExpr: public ExprR {
  public:
    QuantifiedExpr(Quantifier quantifier, std::vector<Expr> variables, Expr formula, Context &context)
        : ExprR(context), _quantifier(quantifier), _variables(std::move(variables)), _formula(std::move(formula)) {}

    ~QuantifiedExpr() override;

    //*- getters

    Quantifier quantifier() const { return _quantifier; }

    const std::vector<Expr> &variables() const { return _variables; }

    const Expr &formula() const { return _formula; }

    bool is_quantified() const override;
    Sort sort() const override;

    //*- methods

    bool sy_equals(const Expr &other) const override;

    void accept(ExprVisitor &visitor) const override;

  private:
    Quantifier _quantifier;
    std::vector<Expr> _variables;
    Expr _formula;
  };

} // namespace termface::core
