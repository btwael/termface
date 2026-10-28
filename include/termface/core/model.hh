// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <stdexcept>

#include "termface/core/expr.hh"
#include "termface/core/sort.hh"
#include "termface/core/universe.hh"
#include "termface/core/value.hh"

namespace termface::core {

  class Context;

  //*-- Model
  class ModelR {
  public:
    explicit ModelR(Context &context) : _context(context) {}

    virtual ~ModelR();

    //*- getters

    Context &context() const { return _context; }

    /// Returns the universe of a sort in a model (useful for uninterpreted sorts).
    virtual Universe universe(const Sort &sort) = 0;

    //*- methods

    /// Checks whether the given constant/symbol is given an interpretation by the model.
    virtual bool defines(const Expr &symbol) const = 0;

    /// Returns the interpretation of given constant/symbol in the model.
    virtual Value value(const Expr &symbol) const = 0;

    /// Evaluate the interpretation of given expression in the model.
    virtual Value eval(const Expr &expr) const = 0;

  private:
    Context &_context;
  };

  using Model = std::shared_ptr<ModelR>;

  //*-- ModelEvaluationError
  class ModelEvaluationError: public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
  };

  //*-- LambdaInterpretation
  /// Lambda representation of a function or array interpretation in a model.
  struct LambdaInterpretation {
    Sort sort;
    std::vector<Expr> parameters;
    Expr body;
  };

  //*-- InterpretationSlot
  struct InterpretationSlot {
    Expr internal_symbol;
    LambdaInterpretation definition;
  };

  //*-- ModelState
  class ModelState: public std::enable_shared_from_this<ModelState> {
  public:
    explicit ModelState(Context &context) : _context(context) {}

    //*- getters

    Context &context() const { return _context; }

    const InterpretationSlot &interpretation(InterpretationId id) const;

    Value value(InterpretationId id) const;

    std::shared_ptr<FunctionValue> function(InterpretationId id) const;

    std::shared_ptr<ArrayValue> array(InterpretationId id) const;

    //*- methods

    InterpretationId reserve_function(Expr internal_symbol, std::shared_ptr<UFSort> sort);

    InterpretationId reserve_array(Expr internal_symbol, std::shared_ptr<ArraySort> sort);

    void define_function(InterpretationId id, std::vector<Expr> parameters, Expr body);

    void define_array(InterpretationId id, Expr parameter, Expr body);

    void define_array(InterpretationId id, std::vector<Expr> parameters, Expr body);

    Value apply(InterpretationId id, std::vector<Value> arguments) const;

    // Expand a complete application, closing references to other saved interpretations.
    Expr instantiate(InterpretationId id, std::vector<Expr> arguments) const;

  private:
    InterpretationId _reserve(Expr internal_symbol, Sort sort);

    void _define(InterpretationId id, std::vector<Expr> parameters, Expr body);

    Context &_context;
    std::vector<InterpretationSlot> _interpretations;
  };

} // namespace termface::core
