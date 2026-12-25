// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <string_view>
#include <map>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include "termface/core/expr.hh"
#include "termface/core/simplifier.hh"
#include "termface/core/sort.hh"
#include "termface/core/universe.hh"
#include "termface/core/value.hh"

namespace termface::core {

  class Context;

  //*-- EnumType
  /// A declared finite enumeration and its member expressions.
  class EnumType {
  public:
    //*- getters

    const std::shared_ptr<EnumSort> &sort() const { return _sort; }
    const std::vector<std::string> &member_names() const { return _sort->members(); }
    const std::vector<Expr> &members() const { return _members; }
    const Universe &universe() const { return _universe; }

    //*- methods

    Expr constant(std::string name) const;
    Expr member(std::string_view name) const;

  private:
    friend class Context;

    EnumType(std::shared_ptr<EnumSort> sort, Context &context);

    Context *_context;
    std::shared_ptr<EnumSort> _sort;
    std::vector<Expr> _members;
    Universe _universe;
  };

  //*-- DatatypeType
  class DatatypeType {
  public:
    DatatypeType(std::shared_ptr<DatatypeSort> sort, Context &context) : _sort(std::move(sort)), _context(&context) {}

    const std::shared_ptr<DatatypeSort> &sort() const { return _sort; }
    Expr constant(std::string name) const;
    Expr make(std::string_view constructor, std::vector<Expr> fields = {}) const;
    Expr is(std::string_view constructor, Expr value) const;
    Expr select(std::string_view field, Expr value) const;

  private:
    void _validate() const;
    std::shared_ptr<DatatypeSort> _sort;
    Context *_context;
  };

  //*-- DatatypeGroup
  /// Builds one or more mutually recursive, monomorphic datatypes.
  class DatatypeGroup {
  private:
    struct State {
      explicit State(Context &context) : context(&context) {}
      Context *context;
      std::vector<std::shared_ptr<DatatypeSort>> sorts;
      bool built = false;
    };

  public:
    class Declaration {
    public:
      /// A field-sort reference; the sort becomes usable after build().
      Sort ref() const { return _sort; }
      void add_constructor(std::string name, std::vector<DatatypeSort::Field> fields = {});

    private:
      friend class DatatypeGroup;
      Declaration(std::shared_ptr<State> state, std::shared_ptr<DatatypeSort> sort)
          : _state(std::move(state)), _sort(std::move(sort)) {}

      std::shared_ptr<State> _state;
      std::shared_ptr<DatatypeSort> _sort;
    };

    explicit DatatypeGroup(Context &context) : _state(std::make_shared<State>(context)) {}

    Declaration declare(std::string name);
    /// Validates well-foundedness and publishes all group members together.
    std::unordered_map<std::string, DatatypeType> build();

  private:
    std::shared_ptr<State> _state;
  };

  //*-- Context
  class Context {
  public:
    Context();

    ~Context();

    //*- methods

    Expr constant(std::string name, Sort sort) const;
    /// Creates a constant whose name has not previously been used in this context.
    Expr fresh_constant(std::string prefix, Sort sort) const;

    /// Declares a finite enumeration. Names must be non-empty and unique within the context.
    EnumType enumeration(std::string name, std::vector<std::string> members) const;

    DatatypeGroup datatypes() const { return DatatypeGroup(const_cast<Context &>(*this)); }

    struct DatatypeOperation {
      enum class Kind { constructor, tester, selector };
      Kind kind;
      std::shared_ptr<DatatypeSort> sort;
      std::size_t constructor;
      std::size_t field;
    };

    const DatatypeOperation *datatype_operation(const Operator *op) const;

    std::shared_ptr<LambdaFunctionValue> lambda(std::vector<Expr> parameters, Expr body) const;

    Expr apply(const Operator &op, std::vector<Expr> operands) const;
    Expr apply(Expr uf, std::vector<Expr> arguments) const;

    Expr forall(std::initializer_list<Expr> variables, Expr formula) const;
    Expr forall(std::vector<Expr> variables, Expr formula) const;

    Expr exists(std::initializer_list<Expr> variables, Expr formula) const;
    Expr exists(std::vector<Expr> variables, Expr formula) const;

    // not
    Expr Not(Expr operand) const;
    // =>
    Expr implies(Expr left, Expr right) const;
    // and
    Expr And(std::vector<Expr> operands) const;
    Expr And(std::initializer_list<Expr> operands) const;
    Expr And(Expr lhs, Expr rhs) const { return this->And({std::move(lhs), std::move(rhs)}); }
    // or
    Expr Or(std::vector<Expr> operands) const;
    Expr Or(std::initializer_list<Expr> operands) const;
    Expr Or(Expr lhs, Expr rhs) const { return this->Or({std::move(lhs), std::move(rhs)}); }
    // xor
    Expr Xor(std::vector<Expr> operands) const;
    Expr Xor(std::initializer_list<Expr> operands) const;
    Expr Xor(Expr lhs, Expr rhs) const { return this->Xor({std::move(lhs), std::move(rhs)}); }
    // =
    Expr eq(std::vector<Expr> operands) const;
    Expr eq(std::initializer_list<Expr> operands) const;
    Expr eq(Expr lhs, Expr rhs) const { return this->eq({std::move(lhs), std::move(rhs)}); }
    // distinct
    Expr distinct(std::vector<Expr> operands) const;
    Expr distinct(std::initializer_list<Expr> operands) const;
    Expr distinct(Expr lhs, Expr rhs) const { return this->distinct({std::move(lhs), std::move(rhs)}); }
    // ite
    Expr ite(Expr condition, Expr then_case, Expr else_case) const;

    // +
    Expr add(std::vector<Expr> operands) const;
    Expr add(std::initializer_list<Expr> operands) const;
    Expr add(Expr lhs, Expr rhs) const { return this->add({std::move(lhs), std::move(rhs)}); }
    // -
    Expr sub(Expr left, Expr right) const;
    // *
    Expr mul(std::vector<Expr> operands) const;
    Expr mul(std::initializer_list<Expr> operands) const;
    Expr mul(Expr lhs, Expr rhs) const { return this->mul({std::move(lhs), std::move(rhs)}); }
    // /
    Expr div(Expr left, Expr right) const;
    // mod
    Expr mod(Expr left, Expr right) const;
    // abs
    Expr abs(Expr operand) const;
    // -
    Expr neg(Expr operand) const;
    // <
    Expr lt(Expr left, Expr right) const;
    // <=
    Expr le(Expr left, Expr right) const;
    // >
    Expr gt(Expr left, Expr right) const;
    // >=
    Expr ge(Expr left, Expr right) const;

    Expr to_real(Expr operand) const;
    Expr to_int(Expr operand) const;
    Expr is_int(Expr operand) const;

    // select
    Expr select(Expr array, Expr index) const;
    // store
    Expr store(Expr array, Expr index, Expr value) const;

    Expr substitute(Expr expr, std::unordered_map<Expr, Expr> substitutions) const;

    /// Substitutes free constants by identity, freshening binders to avoid capture.
    Expr substitute_free_constants(Expr expr, std::unordered_map<Expr, Expr> substitutions) const;

    Expr eval(Expr expr, std::unordered_map<Expr, Value> values = {},
              std::unordered_map<Sort, Universe> universes = {}) const;

    Expr simplify(Expr expr, std::vector<Simplification> simplifications) const;
    Expr simplify(Expr expr) const;

    /// Returns the syntactically unique free constants and function symbols in first-occurrence order.
    std::vector<Expr> free_variables(const Expr &expr) const;

    std::string to_string(const Expr &expr) const;
    std::string to_string(const Sort &sort) const;

    //*- subspaces

    class BoolContext {
    public:
      struct Operators {
        std::shared_ptr<Operator> Not;
        std::shared_ptr<Operator> And;
        std::shared_ptr<Operator> Or;
        std::shared_ptr<Operator> Xor;
        std::shared_ptr<Operator> implies;
        std::shared_ptr<Operator> ite;
        std::shared_ptr<Operator> eq;
        std::shared_ptr<Operator> distinct;
      };

      explicit BoolContext(Context &context);

      //*- getters

      const Sort &sort() const { return _sort; }

      const Universe &universe() const { return _universe; }

      const Value &value(bool value) const { return value ? _true_v : _false_v; }

      const Expr &True() const { return _true; }

      const Expr &False() const { return _false; }

      //*- methods

      Expr constant(std::string name) const;

      //*- subspaces

      Operators operators;

    private:
      Context &_context;
      Sort _sort;
      Universe _universe;
      Value _true_v, _false_v;
      Expr _true, _false;
    };

    const BoolContext Bool;

    class IntContext {
    public:
      struct Operators {
        std::shared_ptr<Operator> add;
        std::shared_ptr<Operator> sub;
        std::shared_ptr<Operator> mul;
        // TODO: exponentiation, **
        std::shared_ptr<Operator> div;
        std::shared_ptr<Operator> mod;
        std::shared_ptr<Operator> abs;
        std::shared_ptr<Operator> neg;
        std::shared_ptr<Operator> lt;
        std::shared_ptr<Operator> le;
        std::shared_ptr<Operator> gt;
        std::shared_ptr<Operator> ge;
        // TODO: divisible
      };

      explicit IntContext(Context &context);

      //*- getters

      const Sort &sort() const { return _sort; }

      const Universe &universe() const { return _universe; }

      Value value(std::string value) const;

      //*- methods

      Expr constant(std::string name) const;

      //*- subspaces

      Operators operators;

    private:
      Context &_context;
      Sort _sort;
      Universe _universe;
    };

    const IntContext Int;

    class RealContext {
    public:
      struct Operators {
        std::shared_ptr<Operator> add;
        std::shared_ptr<Operator> sub;
        std::shared_ptr<Operator> mul;
        std::shared_ptr<Operator> div;
        std::shared_ptr<Operator> neg;
        std::shared_ptr<Operator> lt;
        std::shared_ptr<Operator> le;
        std::shared_ptr<Operator> gt;
        std::shared_ptr<Operator> ge;
        std::shared_ptr<Operator> to_real;
        std::shared_ptr<Operator> to_int;
        std::shared_ptr<Operator> is_int;
      };

      explicit RealContext(Context &context);

      const Sort &sort() const { return _sort; }
      const Universe &universe() const { return _universe; }
      Value value(std::string value) const;
      Expr constant(std::string name) const;

      Operators operators;

    private:
      Context &_context;
      Sort _sort;
      Universe _universe;
    };

    const RealContext Real;

    class BitVecContext {
    public:
      struct Operation {
        std::string name;
        std::vector<unsigned> indices;
      };

      explicit BitVecContext(Context &context) : _context(context) {}

      Sort sort(unsigned width) const;
      Expr constant(std::string name, unsigned width) const;
      Value value(std::string decimal, unsigned width) const;
      Value binary(std::string bits) const;
      Value hexadecimal(std::string digits) const;

      Expr apply(std::string name, std::vector<Expr> arguments) const;
      Expr apply(std::string name, std::vector<unsigned> indices, std::vector<Expr> arguments) const;
      Expr concat(Expr left, Expr right) const;
      Expr extract(unsigned high, unsigned low, Expr operand) const;
      Expr zero_extend(unsigned amount, Expr operand) const;
      Expr sign_extend(unsigned amount, Expr operand) const;
      Expr add(Expr left, Expr right) const;
      Expr sub(Expr left, Expr right) const;
      Expr mul(Expr left, Expr right) const;
      Expr neg(Expr operand) const;
      Expr ult(Expr left, Expr right) const;
      Expr ule(Expr left, Expr right) const;
      Expr slt(Expr left, Expr right) const;
      Expr sle(Expr left, Expr right) const;
      Expr int_to_bv(unsigned width, Expr operand) const;
      const Operation *operation(const Operator *op) const;

    private:
      Context &_context;
      mutable std::map<unsigned, std::shared_ptr<BitVecSort>> _sorts;
      mutable std::map<std::pair<std::string, std::vector<unsigned>>, std::shared_ptr<Operator>> _operators;
      mutable std::unordered_map<const Operator *, Operation> _operations;
    };

    const BitVecContext BitVec;

    class UFContext {
    public:
      explicit UFContext(Context &context);

      //*- methods

      Sort sort(std::vector<Sort> domain, Sort range) const;

      Expr constant(std::string name, std::vector<Sort> domain, Sort range) const;

      // TODO: universe?

    private:
      Context &_context;
    };

    const UFContext UF;

    class ArrayContext {
    public:
      struct Operators {
        std::shared_ptr<Operator> select;
        std::shared_ptr<Operator> store;
      };

      explicit ArrayContext(Context &context);

      //*- getters

      Sort sort(const Sort &index, const Sort &element) const;

      Expr constant(std::string name, const Sort &index, const Sort &element) const;
      Expr constant(const Sort &index, Expr value) const;

      std::shared_ptr<ArraySort> constant_sort(const Operator *op) const;

      // TODO: universe?

      //*- subspaces

      Operators operators;

    private:
      Context &_context;
      mutable std::vector<std::pair<std::shared_ptr<ArraySort>, std::shared_ptr<Operator>>> _constant_operators;
    };

    const ArrayContext Array;

    /// Finite, Int-indexed arrays. Select uses an explicit out-of-bounds fallback and store is a no-op out of bounds.
    class SizedArrayContext {
    public:
      struct Operators {
        std::shared_ptr<Operator> select;
        std::shared_ptr<Operator> store;
        std::shared_ptr<Operator> size;
        std::shared_ptr<Operator> sum;
        std::shared_ptr<Operator> count;
      };

      explicit SizedArrayContext(Context &context);

      //*- getters

      /// Returns `(SizedArray element)`.
      Sort sort(const Sort &element) const;

      //*- methods

      Expr constant(std::string name, const Sort &element) const;
      /// Constructs a concrete value whose size is `elements.size()`.
      Value value(const Sort &element, std::vector<Value> elements) const;

      Expr select(Expr array, Expr index, Expr fallback) const;
      Expr store(Expr array, Expr index, Expr value) const;
      Expr size(Expr array) const;

      /// Aggregate a SizedArray of Int over [lower, upper) intersected with [0, size).
      /// Both operations return Int and yield zero on an empty interval.
      Expr sum(Expr array, Expr lower, Expr upper) const;
      /// Count occurrences of value, excluding indices outside the array even for value = 0.
      Expr count(Expr array, Expr lower, Expr upper, Expr value) const;

      //*- subspaces

      Operators operators;

    private:
      Context &_context;
      mutable std::vector<std::shared_ptr<SizedArraySort>> _sorts;
    };

    const SizedArrayContext SizedArray;

  private:
    friend class DatatypeType;
    friend class DatatypeGroup;
    const Operator &_datatype_operator(std::shared_ptr<DatatypeSort> sort, DatatypeOperation::Kind kind,
                                       std::size_t constructor, std::size_t field = 0) const;

    mutable std::size_t _fresh_symbol_counter = 0;
    mutable std::unordered_set<std::string> _constant_names;
    mutable std::unordered_map<std::string, std::shared_ptr<EnumSort>> _enum_sorts;
    mutable std::map<std::tuple<const DatatypeSort *, DatatypeOperation::Kind, std::size_t, std::size_t>,
                     std::shared_ptr<Operator>>
            _datatype_operators;
    mutable std::unordered_map<const Operator *, DatatypeOperation> _datatype_operations;
    mutable std::vector<std::vector<std::shared_ptr<DatatypeSort>>> _datatype_groups;
  };

} // namespace termface::core
