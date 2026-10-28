// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <cstddef>
#include <memory>
#include <vector>
#include <termface/core/sort.hh>

namespace termface::core {

  class Context;
  class ExprR;
  using Expr = std::shared_ptr<ExprR>;

  class ModelState;
  using InterpretationId = std::size_t;

  //*-- Value
  class ValueR;
  using Value = std::shared_ptr<ValueR>;

  class ValueR: public std::enable_shared_from_this<ValueR> {
  public:
    explicit ValueR(Context &context) : _context(context) {}

    virtual ~ValueR();

    //*- getters

    Context &context() const { return _context; }

    virtual bool is_bool() const;

    virtual bool is_array() const;

    virtual bool is_function() const;

    virtual bool is_int() const;

    virtual bool is_real() const;

    virtual bool is_bit_vector() const;

    virtual bool is_enum() const;

    virtual bool is_datatype() const;

    virtual bool is_sized_array() const;

    virtual Sort sort() const = 0;

    //*- methods

    /// Check if this value is equal to `other`.
    virtual bool equals(const Value &other) const = 0;

    virtual std::string to_string() const = 0;

    virtual Expr expr() const;

  private:
    Context &_context;
  };

  //*-- BoolValue
  class BoolValue: public ValueR {
  public:
    BoolValue(bool value, Context &context) : ValueR(context), _value(value) {}

    ~BoolValue() override;

    //*- getters

    bool value() const { return _value; };

    bool is_bool() const override;
    Sort sort() const override;

    //*- methods

    bool equals(const Value &value) const override;
    std::string to_string() const override;

    Expr expr() const override;

  private:
    bool _value;
  };

  //*-- IntValue
  class IntValue: public ValueR {
  public:
    IntValue(std::string value, Context &context) : ValueR(context), _value(std::move(value)) {}

    ~IntValue() override;

    //*- getters

    std::string value() const { return _value; };

    bool is_int() const override;
    Sort sort() const override;

    //*- methods

    bool equals(const Value &value) const override;
    std::string to_string() const override;

  private:
    std::string _value;
  };

  //*-- RealValue
  /// An exact rational; accepts integer, decimal, or numerator/denominator text.
  class RealValue: public ValueR {
  public:
    RealValue(std::string value, Context &context);

    ~RealValue() override;

    std::string numerator() const { return _negative ? "-" + _numerator : _numerator; }
    const std::string &denominator() const { return _denominator; }

    bool is_real() const override;
    Sort sort() const override;
    bool equals(const Value &other) const override;
    std::string to_string() const override;

  private:
    bool _negative = false;
    std::string _numerator;
    std::string _denominator;
  };

  //*-- BitVecValue
  /// An unsigned bit pattern whose length is exactly the width of its sort.
  class BitVecValue: public ValueR {
  public:
    BitVecValue(std::shared_ptr<BitVecSort> sort, std::string bits, Context &context);

    ~BitVecValue() override;

    //*- getters

    const std::string &bits() const { return _bits; }

    bool is_bit_vector() const override;
    Sort sort() const override;

    //*- methods

    bool equals(const Value &other) const override;
    std::string to_string() const override;

  private:
    std::shared_ptr<BitVecSort> _sort;
    std::string _bits;
  };

  //*-- EnumValue
  class EnumValue: public ValueR {
  public:
    EnumValue(std::shared_ptr<EnumSort> sort, std::size_t index, Context &context);

    ~EnumValue() override;

    //*- getters

    const std::shared_ptr<EnumSort> &enum_sort() const { return _sort; }
    std::size_t index() const { return _index; }
    const std::string &member() const;

    bool is_enum() const override;
    Sort sort() const override;

    //*- methods

    bool equals(const Value &value) const override;
    std::string to_string() const override;

  private:
    std::shared_ptr<EnumSort> _sort;
    std::size_t _index;
  };

  //*-- DatatypeValue
  class DatatypeValue: public ValueR {
  public:
    DatatypeValue(std::shared_ptr<DatatypeSort> sort, std::size_t constructor, std::vector<Value> fields,
                  Context &context);

    ~DatatypeValue() override;

    const std::shared_ptr<DatatypeSort> &datatype_sort() const { return _sort; }
    std::size_t constructor() const { return _constructor; }
    const std::vector<Value> &fields() const { return _fields; }

    bool is_datatype() const override;
    Sort sort() const override;
    bool equals(const Value &other) const override;
    std::string to_string() const override;

  private:
    std::shared_ptr<DatatypeSort> _sort;
    std::size_t _constructor;
    std::vector<Value> _fields;
  };

  //*-- SizedArrayValue
  /// A concrete sized array containing exactly `size()` elements.
  class SizedArrayValue: public ValueR {
  public:
    SizedArrayValue(std::shared_ptr<SizedArraySort> sort, std::vector<Value> elements, Context &context);

    ~SizedArrayValue() override;

    //*- getters

    const Sort &element() const { return _sort->element(); }
    const std::vector<Value> &elements() const { return _elements; }
    std::size_t size() const { return _elements.size(); }

    bool is_sized_array() const override;
    Sort sort() const override;

    //*- methods

    bool equals(const Value &value) const override;
    std::string to_string() const override;

  private:
    std::shared_ptr<SizedArraySort> _sort;
    std::vector<Value> _elements;
  };

  //*-- FunctionValue
  class FunctionValue: public ValueR {
  public:
    ~FunctionValue() override;

    //*- getters

    std::size_t arity() const { return domain().size(); }

    const std::vector<Sort> &domain() const;

    const Sort &range() const;

    bool is_function() const override;
    Sort sort() const override;

    //*- methods

    /// Substitute the function parameters with expression arguments without expanding dependencies.
    Expr instantiate(std::vector<Expr> arguments) const;

    Value apply(std::vector<Value> arguments) const;

  protected:
    FunctionValue(Context &context, std::shared_ptr<UFSort> sort);

    virtual Expr _instantiate(std::vector<Expr> arguments) const = 0;

    virtual Value _apply(std::vector<Value> arguments) const = 0;

  private:
    std::shared_ptr<UFSort> _sort;
  };

  //*-- LambdaFunctionValue
  class LambdaFunctionValue: public FunctionValue {
  public:
    LambdaFunctionValue(std::vector<Expr> parameters, Expr body, Context &context);

    ~LambdaFunctionValue() override;

    //*- getters

    const std::vector<Expr> &parameters() const { return _parameters; }

    const Expr &body() const { return _body; }

    //*- methods

    bool equals(const Value &other) const override;

    std::string to_string() const override;

  protected:
    Expr _instantiate(std::vector<Expr> arguments) const override;

    Value _apply(std::vector<Value> arguments) const override;

  private:
    std::vector<Expr> _parameters;
    Expr _body;
  };

  //*-- ModelFunctionValue
  class ModelFunctionValue: public FunctionValue {
  public:
    ~ModelFunctionValue() override;

    //*- getters

    const std::vector<Expr> &parameters() const;

    const Expr &body() const;

    //*- methods

    bool equals(const Value &other) const override;

    std::string to_string() const override;

  protected:
    Expr _instantiate(std::vector<Expr> arguments) const override;

    Value _apply(std::vector<Value> arguments) const override;

  private:
    friend class ModelState;

    ModelFunctionValue(Context &context, std::shared_ptr<const ModelState> state, InterpretationId id,
                       std::shared_ptr<UFSort> sort);

    std::shared_ptr<const ModelState> _state;
    InterpretationId _id;
  };

  //*-- ArrayValue
  class ArrayValue: public ValueR {
  public:
    ~ArrayValue() override;

    //*- getters

    const Sort &index() const;

    const Sort &element() const;

    bool is_array() const override;
    Sort sort() const override;

    //*- methods

    Value select(Value index) const;

    // Read at a symbolic index while retaining this fixed array interpretation.
    Expr select(Expr index) const;

    bool equals(const Value &other) const override;

  protected:
    ArrayValue(Context &context, std::shared_ptr<const ModelState> state, InterpretationId id,
               std::shared_ptr<ArraySort> sort, std::vector<Value> captured);

    const std::shared_ptr<const ModelState> &state() const { return _state; }

    InterpretationId id() const { return _id; }

    const std::vector<Value> &captured() const { return _captured; }

  private:
    std::shared_ptr<const ModelState> _state;
    InterpretationId _id;
    std::shared_ptr<ArraySort> _sort;
    std::vector<Value> _captured;
  };

  //*-- LambdaArrayValue
  class LambdaArrayValue: public ArrayValue {
  public:
    ~LambdaArrayValue() override;

    //*- getters

    const Expr &parameter() const;

    const Expr &body() const;

    std::string to_string() const override;

  private:
    friend class ModelState;

    LambdaArrayValue(Context &context, std::shared_ptr<const ModelState> state, InterpretationId id,
                     std::shared_ptr<ArraySort> sort, std::vector<Value> captured = {});
  };

  // TODO: this is functional enough, but for optimization and usage of array as literal we may need to add
  //  const array values...

} // namespace termface::core
