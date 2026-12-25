// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/context.hh"

#include <algorithm>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include "termface/core/evaluator.hh"
#include "termface/core/model.hh"
#include "termface/core/printer.hh"
#include "termface/core/substituter.hh"
#include "termface/core/simplifier.hh"

namespace termface::core {

  namespace {

    // TODO: organize helpers

    std::string _trim_ascii(std::string_view input) {
      std::size_t start = 0;
      while(start < input.size() && std::isspace(static_cast<unsigned char>(input[start])) != 0) { start++; }
      std::size_t end = input.size();
      while(end > start && std::isspace(static_cast<unsigned char>(input[end - 1])) != 0) { end--; }
      return std::string(input.substr(start, end - start));
    }

    std::optional<long long> _parse_int_text(std::string_view input) {
      auto trimmed = _trim_ascii(input);
      if(trimmed.empty()) { return std::nullopt; }

      std::string_view view(trimmed);
      if(view.starts_with("(-") && view.size() >= 3 && view.back() == ')') {
        auto inner = _trim_ascii(view.substr(2, view.size() - 3));
        if(inner.empty()) { return std::nullopt; }
        auto inner_value = _parse_int_text(inner);
        if(!inner_value) { return std::nullopt; }
        if(*inner_value == std::numeric_limits<long long>::min()) { return std::nullopt; }
        return -*inner_value;
      }

      std::size_t idx = 0;
      try {
        long long value = std::stoll(trimmed, &idx, 10);
        if(idx != trimmed.size()) { return std::nullopt; }
        return value;
      } catch(const std::exception &) { return std::nullopt; }
    }

    bool _same_sort_domain(const std::vector<Sort> &domain, const Sort &sort, std::size_t minimum_arity) {
      return domain.size() >= minimum_arity && std::all_of(domain.begin(), domain.end(), [&sort](const Sort &argument) {
               return sort->equals(argument);
             });
    }

    bool _homogeneous_domain(const std::vector<Sort> &domain, std::size_t minimum_arity) {
      return domain.size() >= minimum_arity && _same_sort_domain(domain, domain.front(), minimum_arity);
    }

    std::optional<bool> _value_to_bool(const Value &value) {
      auto as_bool = std::dynamic_pointer_cast<BoolValue>(value);
      if(!as_bool) { return std::nullopt; }
      return as_bool->value();
    }

    std::optional<long long> _value_to_int(const Value &value) {
      auto as_int = std::dynamic_pointer_cast<IntValue>(value);
      if(!as_int) { return std::nullopt; }
      return _parse_int_text(as_int->value());
    }

    // IntValue preserves spelling for syntactic comparisons. The equality operator
    // uses the same numeric interpretation as arithmetic and SizedArray.count.
    std::optional<bool> _literal_equality(const Value &left, const Value &right) {
      if(left->equals(right)) { return true; }
      if(!left->is_int()) { return false; }
      auto x = _value_to_int(left), y = _value_to_int(right);
      if(!x || !y) { return std::nullopt; }
      return *x == *y;
    }

    struct SmallRational {
      long long numerator;
      long long denominator;
    };

    std::optional<SmallRational> _value_to_real(const Value &value) {
      auto real = std::dynamic_pointer_cast<RealValue>(value);
      if(!real) { return std::nullopt; }
      auto numerator = _parse_int_text(real->numerator());
      auto denominator = _parse_int_text(real->denominator());
      if(!numerator || !denominator) { return std::nullopt; }
      return SmallRational{*numerator, *denominator};
    }

    std::optional<Value> _real_value(Context &context, __int128 numerator, __int128 denominator) {
      if(denominator == 0) { return std::nullopt; }
      if(denominator < 0) {
        numerator = -numerator;
        denominator = -denominator;
      }
      auto absolute = [](__int128 value) { return value < 0 ? -value : value; };
      auto left = absolute(numerator);
      auto right = denominator;
      while(right != 0) {
        auto remainder = left % right;
        left = right;
        right = remainder;
      }
      numerator /= left;
      denominator /= left;
      if(numerator < std::numeric_limits<long long>::min() || numerator > std::numeric_limits<long long>::max() ||
         denominator > std::numeric_limits<long long>::max()) {
        return std::nullopt;
      }
      return context.Real.value(std::to_string(static_cast<long long>(numerator)) + "/" +
                                std::to_string(static_cast<long long>(denominator)));
    }

    bool _add_overflow(long long left, long long right, long long &out) {
      if((right > 0 && left > std::numeric_limits<long long>::max() - right) ||
         (right < 0 && left < std::numeric_limits<long long>::min() - right)) {
        return true;
      }
      out = left + right;
      return false;
    }


    bool _mul_overflow(long long left, long long right, long long &out) {
      __int128 result = static_cast<__int128>(left) * static_cast<__int128>(right);
      if(result > std::numeric_limits<long long>::max() || result < std::numeric_limits<long long>::min()) {
        return true;
      }
      out = static_cast<long long>(result);
      return false;
    }

    bool _div_mod_euclidean(long long left, long long right, long long &quotient, long long &remainder) {
      if(right == 0) { return false; }
      quotient = left / right;
      remainder = left % right;
      if(remainder != 0 && ((remainder > 0) != (right > 0))) {
        quotient -= (right > 0 ? 1 : -1);
        remainder += right;
      }
      return true;
    }

    Value _make_array_value(Context &context, const std::shared_ptr<ArraySort> &sort, Expr parameter, Expr body) {
      auto state = std::make_shared<ModelState>(context);
      auto symbol = context.fresh_constant("$array", sort);
      auto id = state->reserve_array(std::move(symbol), sort);
      state->define_array(id, std::move(parameter), std::move(body));
      return state->array(id);
    }

  } // namespace

  //*-- EnumType
  EnumType::EnumType(std::shared_ptr<EnumSort> sort, Context &context) : _context(&context), _sort(std::move(sort)) {
    std::vector<Value> values;
    values.reserve(_sort->members().size());
    _members.reserve(_sort->members().size());
    for(std::size_t i = 0; i < _sort->members().size(); ++i) {
      auto value = std::make_shared<EnumValue>(_sort, i, *_context);
      values.push_back(value);
      _members.push_back(value->expr());
    }
    _universe = std::make_shared<EnumUniverse>(_sort, std::move(values));
  }

  Expr EnumType::constant(std::string name) const { return _context->constant(std::move(name), _sort); }

  Expr EnumType::member(std::string_view name) const {
    for(std::size_t i = 0; i < _sort->members().size(); ++i) {
      if(_sort->members().at(i) == name) { return _members.at(i); }
    }
    throw std::invalid_argument("unknown enum member: " + std::string(name));
  }

  //*-- Context
  Context::Context()
      : Bool(*this), Int(*this), Real(*this), BitVec(*this), UF(*this), Array(*this), SizedArray(*this) {}

  Context::~Context() = default;

  Expr Context::constant(std::string name, Sort sort) const {
    _constant_names.insert(name);
    return std::make_shared<Constant>(std::move(name), std::move(sort), const_cast<Context &>(*this));
  }

  Expr Context::fresh_constant(std::string prefix, Sort sort) const {
    if(!sort) { throw std::invalid_argument("fresh constant expects a non-null sort"); }
    std::string name;
    do { name = prefix + "!" + std::to_string(_fresh_symbol_counter++); } while(_constant_names.contains(name));
    return constant(std::move(name), std::move(sort));
  }

  EnumType Context::enumeration(std::string name, std::vector<std::string> members) const {
    if(name.empty()) { throw std::invalid_argument("enum name is empty"); }
    if(members.empty()) { throw std::invalid_argument("enum requires at least one member"); }
    if(_enum_sorts.contains(name)) { throw std::invalid_argument("enum is already declared: " + name); }

    std::unordered_set<std::string> names;
    names.reserve(members.size());
    for(const auto &member: members) {
      if(member.empty()) { throw std::invalid_argument("enum member name is empty"); }
      if(!names.insert(member).second) { throw std::invalid_argument("duplicate enum member: " + member); }
    }

    auto &context = const_cast<Context &>(*this);
    auto sort = std::shared_ptr<EnumSort>(new EnumSort(name, std::move(members), context));
    _enum_sorts.emplace(std::move(name), sort);
    return EnumType(std::move(sort), context);
  }

  std::shared_ptr<LambdaFunctionValue> Context::lambda(std::vector<Expr> parameters, Expr body) const {
    auto &mutable_context = const_cast<Context &>(*this);
    return std::make_shared<LambdaFunctionValue>(std::move(parameters), std::move(body), mutable_context);
  }

  Expr Context::apply(const Operator &op, std::vector<Expr> operands) const {
    std::vector<Sort> sorts;
    sorts.reserve(operands.size());
    for(const auto &operand: operands) { sorts.push_back(operand->sort()); }

    if(!op.accepts(sorts)) {
      std::string message = "operand sorts do not match operator domain: " + op.name() + " applied to (";
      for(std::size_t i = 0; i < sorts.size(); i++) {
        if(i != 0) { message += " "; }
        message += to_string(sorts.at(i));
      }
      message += ")";
      throw std::invalid_argument(message);
    }

    if(operands.size() == 1 && op.singleton_identity()) { return operands.front(); }

    auto &mutable_context = const_cast<Context &>(*this);
    return std::make_shared<OpAppExpr>(&op, std::move(operands), mutable_context);
  }

  Expr Context::apply(Expr uf, std::vector<Expr> arguments) const {
    auto uf_sort = std::dynamic_pointer_cast<UFSort>(uf->sort());
    if(!uf_sort) { throw std::invalid_argument("expression is not an uninterpreted function"); }

    const auto &domain = uf_sort->domain();
    if(arguments.size() != domain.size()) {
      throw std::invalid_argument("argument count does not match function domain");
    }
    for(std::size_t i = 0, length = arguments.size(); i < length; i++) {
      if(!domain.at(i)->equals(arguments.at(i)->sort())) {
        throw std::invalid_argument("argument sort does not match function domain");
      }
    }

    auto &mutable_context = const_cast<Context &>(*this);
    return std::make_shared<UFAppExpr>(std::move(uf), std::move(arguments), mutable_context);
  }

  Expr Context::forall(std::initializer_list<Expr> variables, Expr formula) const {
    return forall(std::vector<Expr>(variables), std::move(formula));
  }

  Expr Context::forall(std::vector<Expr> variables, Expr formula) const {
    if(!formula->sort()->equals(Bool.sort())) { throw std::invalid_argument("forall expects Bool formula"); }
    for(const auto &var: variables) {
      if(!var->is_constant()) { throw std::invalid_argument("forall expects variables to be constants"); }
    }

    auto &mutable_context = const_cast<Context &>(*this);
    return std::make_shared<QuantifiedExpr>(Quantifier::forall, std::move(variables), std::move(formula),
                                            mutable_context);
  }

  Expr Context::exists(std::initializer_list<Expr> variables, Expr formula) const {
    return exists(std::vector<Expr>(variables), std::move(formula));
  }

  Expr Context::exists(std::vector<Expr> variables, Expr formula) const {
    if(!formula->sort()->equals(Bool.sort())) { throw std::invalid_argument("exists expects Bool formula"); }
    for(const auto &var: variables) {
      if(!var->is_constant()) { throw std::invalid_argument("exists expects variables to be constants"); }
    }

    auto &mutable_context = const_cast<Context &>(*this);
    return std::make_shared<QuantifiedExpr>(Quantifier::exists, std::move(variables), std::move(formula),
                                            mutable_context);
  }

  Expr Context::Not(Expr operand) const { return apply(*Bool.operators.Not, std::vector<Expr>{std::move(operand)}); }

  Expr Context::And(std::vector<Expr> operands) const { return apply(*Bool.operators.And, std::move(operands)); }

  Expr Context::And(std::initializer_list<Expr> operands) const { return And(std::vector<Expr>(operands)); }

  Expr Context::Or(std::vector<Expr> operands) const { return apply(*Bool.operators.Or, std::move(operands)); }

  Expr Context::Or(std::initializer_list<Expr> operands) const { return Or(std::vector<Expr>(operands)); }

  Expr Context::Xor(std::vector<Expr> operands) const { return apply(*Bool.operators.Xor, std::move(operands)); }

  Expr Context::Xor(std::initializer_list<Expr> operands) const { return Xor(std::vector<Expr>(operands)); }

  Expr Context::implies(Expr left, Expr right) const {
    return apply(*Bool.operators.implies, std::vector<Expr>{std::move(left), std::move(right)});
  }

  Expr Context::ite(Expr condition, Expr then_case, Expr else_case) const {
    return apply(*Bool.operators.ite,
                 std::vector<Expr>{std::move(condition), std::move(then_case), std::move(else_case)});
  }

  Expr Context::eq(std::vector<Expr> operands) const { return apply(*Bool.operators.eq, std::move(operands)); }

  Expr Context::eq(std::initializer_list<Expr> operands) const { return eq(std::vector<Expr>(operands)); }

  Expr Context::distinct(std::vector<Expr> operands) const {
    return apply(*Bool.operators.distinct, std::move(operands));
  }

  Expr Context::distinct(std::initializer_list<Expr> operands) const { return distinct(std::vector<Expr>(operands)); }

  Expr Context::add(std::vector<Expr> operands) const {
    if(operands.empty()) { throw std::invalid_argument("add requires at least one operand"); }
    auto target_sort = operands.front()->sort();
    if(target_sort->equals(Int.sort())) { return apply(*Int.operators.add, std::move(operands)); }
    if(target_sort->equals(Real.sort())) { return apply(*Real.operators.add, std::move(operands)); }
    if(target_sort->is_bit_vector()) { return BitVec.apply("bvadd", std::move(operands)); }
    throw std::invalid_argument("unsupported sort for add");
  }

  Expr Context::add(std::initializer_list<Expr> operands) const { return add(std::vector<Expr>(operands)); }

  Expr Context::sub(Expr left, Expr right) const {
    auto l_sort = left->sort();
    if(l_sort->equals(Int.sort())) {
      return apply(*Int.operators.sub, std::vector<Expr>{std::move(left), std::move(right)});
    }
    if(l_sort->equals(Real.sort())) {
      return apply(*Real.operators.sub, std::vector<Expr>{std::move(left), std::move(right)});
    }
    if(l_sort->is_bit_vector()) { return BitVec.apply("bvsub", {std::move(left), std::move(right)}); }
    throw std::invalid_argument("unsupported sort for sub");
  }

  Expr Context::mul(std::vector<Expr> operands) const {
    if(operands.empty()) { throw std::invalid_argument("mul requires at least one operand"); }
    auto target_sort = operands.front()->sort();
    if(target_sort->equals(Int.sort())) { return apply(*Int.operators.mul, std::move(operands)); }
    if(target_sort->equals(Real.sort())) { return apply(*Real.operators.mul, std::move(operands)); }
    if(target_sort->is_bit_vector()) { return BitVec.apply("bvmul", std::move(operands)); }
    throw std::invalid_argument("unsupported sort for mul");
  }

  Expr Context::mul(std::initializer_list<Expr> operands) const { return mul(std::vector<Expr>(operands)); }

  Expr Context::neg(Expr operand) const {
    auto sort = operand->sort();
    if(sort->equals(Int.sort())) { return apply(*Int.operators.neg, std::vector<Expr>{std::move(operand)}); }
    if(sort->equals(Real.sort())) { return apply(*Real.operators.neg, std::vector<Expr>{std::move(operand)}); }
    if(sort->is_bit_vector()) { return BitVec.apply("bvneg", {std::move(operand)}); }
    throw std::invalid_argument("unsupported sort for neg");
  }

  Expr Context::div(Expr left, Expr right) const {
    auto l_sort = left->sort();
    if(l_sort->equals(Int.sort())) {
      return apply(*Int.operators.div, std::vector<Expr>{std::move(left), std::move(right)});
    }
    if(l_sort->equals(Real.sort())) {
      return apply(*Real.operators.div, std::vector<Expr>{std::move(left), std::move(right)});
    }
    /*if(std::dynamic_pointer_cast<BitVecSort>(l_sort)) {
      return apply(*BitVec.operators.udiv, std::vector<Expr>{std::move(left), std::move(right)});
    }*/
    throw std::invalid_argument("unsupported sort for div");
  }

  Expr Context::mod(Expr left, Expr right) const {
    auto l_sort = left->sort();
    if(l_sort->equals(Int.sort())) {
      return apply(*Int.operators.mod, std::vector<Expr>{std::move(left), std::move(right)});
    }
    /*if(std::dynamic_pointer_cast<BitVecSort>(l_sort)) {
      return apply(*BitVec.operators.urem, std::vector<Expr>{std::move(left), std::move(right)});
    }*/
    throw std::invalid_argument("unsupported sort for mod");
  }

  Expr Context::abs(Expr operand) const {
    auto sort = operand->sort();
    if(sort->equals(Int.sort())) { return apply(*Int.operators.abs, std::vector<Expr>{std::move(operand)}); }
    throw std::invalid_argument("unsupported sort for abs");
  }

  Expr Context::lt(Expr left, Expr right) const {
    auto l_sort = left->sort();
    if(l_sort->equals(Int.sort())) {
      return apply(*Int.operators.lt, std::vector<Expr>{std::move(left), std::move(right)});
    }
    if(l_sort->equals(Real.sort())) {
      return apply(*Real.operators.lt, std::vector<Expr>{std::move(left), std::move(right)});
    }
    throw std::invalid_argument("unsupported sort for lt");
  }

  Expr Context::le(Expr left, Expr right) const {
    auto l_sort = left->sort();
    if(l_sort->equals(Int.sort())) {
      return apply(*Int.operators.le, std::vector<Expr>{std::move(left), std::move(right)});
    }
    if(l_sort->equals(Real.sort())) {
      return apply(*Real.operators.le, std::vector<Expr>{std::move(left), std::move(right)});
    }
    throw std::invalid_argument("unsupported sort for le");
  }

  Expr Context::gt(Expr left, Expr right) const {
    auto l_sort = left->sort();
    if(l_sort->equals(Int.sort())) {
      return apply(*Int.operators.gt, std::vector<Expr>{std::move(left), std::move(right)});
    }
    if(l_sort->equals(Real.sort())) {
      return apply(*Real.operators.gt, std::vector<Expr>{std::move(left), std::move(right)});
    }
    throw std::invalid_argument("unsupported sort for gt");
  }

  Expr Context::ge(Expr left, Expr right) const {
    auto l_sort = left->sort();
    if(l_sort->equals(Int.sort())) {
      return apply(*Int.operators.ge, std::vector<Expr>{std::move(left), std::move(right)});
    }
    if(l_sort->equals(Real.sort())) {
      return apply(*Real.operators.ge, std::vector<Expr>{std::move(left), std::move(right)});
    }
    throw std::invalid_argument("unsupported sort for ge");
  }

  Expr Context::to_real(Expr operand) const { return apply(*Real.operators.to_real, {std::move(operand)}); }

  Expr Context::to_int(Expr operand) const { return apply(*Real.operators.to_int, {std::move(operand)}); }

  Expr Context::is_int(Expr operand) const { return apply(*Real.operators.is_int, {std::move(operand)}); }

  Expr Context::select(Expr array, Expr index) const {
    if(!array) { throw std::invalid_argument("select array is null"); }
    if(!index) { throw std::invalid_argument("select index is null"); }
    return apply(*Array.operators.select, {std::move(array), std::move(index)});
  }

  Expr Context::store(Expr array, Expr index, Expr value) const {
    if(!array) { throw std::invalid_argument("store array is null"); }
    if(!index) { throw std::invalid_argument("store index is null"); }
    if(!value) { throw std::invalid_argument("store value is null"); }
    return apply(*Array.operators.store, {std::move(array), std::move(index), std::move(value)});
  }

  Expr Context::substitute(Expr expr, std::unordered_map<Expr, Expr> substitutions) const {
    auto &mutable_context = const_cast<Context &>(*this);
    Substituter substituter(mutable_context, std::move(substitutions));
    return substituter.substitute(expr);
  }

  Expr Context::substitute_free_constants(Expr expr, std::unordered_map<Expr, Expr> substitutions) const {
    auto &mutable_context = const_cast<Context &>(*this);
    Substituter substituter(mutable_context, std::move(substitutions), SubstitutionMode::free_constants);
    return substituter.substitute(expr);
  }

  Expr Context::eval(Expr expr, std::unordered_map<Expr, Value> values,
                     std::unordered_map<Sort, Universe> universes) const {
    auto &mutable_context = const_cast<Context &>(*this);
    Evaluator evaluator(mutable_context, std::move(values), std::move(universes));
    return simplify(evaluator.eval(expr));
  }

  Expr Context::simplify(Expr expr, std::vector<Simplification> simplifications) const {
    auto &mutable_context = const_cast<Context &>(*this);
    Simplifier simplifier(mutable_context, std::move(simplifications));
    return simplifier.simplify(expr);
  }

  Expr Context::simplify(Expr expr) const {
    return simplify(std::move(expr),
                    {Simplification::associative_flatten, Simplification::literal_folding,
                     Simplification::neutral_elements, Simplification::absorbing_elements, Simplification::idempotent,
                     Simplification::involutive, Simplification::quantifier_merge_nested,
                     Simplification::quantifier_eliminate_unused});
  }

  std::string Context::to_string(const Expr &expr) const { return core::to_string(expr); }

  std::string Context::to_string(const Sort &sort) const { return core::to_string(sort); }

  //*-- Context::BoolContext
  Context::BoolContext::BoolContext(Context &context) : _context(context) {
    _sort = std::make_shared<BoolSort>(_context);
    _universe = std::make_shared<BoolUniverse>(_sort);
    _true_v = std::make_shared<BoolValue>(true, _context);
    _false_v = std::make_shared<BoolValue>(false, _context);

    _true = std::make_shared<Literal>(_true_v, _context);
    _false = std::make_shared<Literal>(_false_v, _context);

    auto eval_not = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 1) { return std::nullopt; }
      auto operand = _value_to_bool(args.at(0));
      if(!operand) { return std::nullopt; }
      return ctx->Bool.value(!*operand);
    };

    auto eval_and = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.empty()) { return std::nullopt; }
      bool result = true;
      for(const auto &arg: args) {
        auto value = _value_to_bool(arg);
        if(!value) { return std::nullopt; }
        result = result && *value;
      }
      return ctx->Bool.value(result);
    };

    auto eval_or = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.empty()) { return std::nullopt; }
      bool result = false;
      for(const auto &arg: args) {
        auto value = _value_to_bool(arg);
        if(!value) { return std::nullopt; }
        result = result || *value;
      }
      return ctx->Bool.value(result);
    };

    auto eval_xor = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.empty()) { return std::nullopt; }
      bool result = false;
      for(const auto &arg: args) {
        auto value = _value_to_bool(arg);
        if(!value) { return std::nullopt; }
        result = result != *value;
      }
      return ctx->Bool.value(result);
    };

    auto eval_implies = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 2) { return std::nullopt; }
      auto left = _value_to_bool(args.at(0));
      auto right = _value_to_bool(args.at(1));
      if(!left || !right) { return std::nullopt; }
      return ctx->Bool.value((!*left) || *right);
    };

    auto eval_ite = [](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 3) { return std::nullopt; }
      auto condition = _value_to_bool(args.at(0));
      if(!condition) { return std::nullopt; }
      return *condition ? args.at(1) : args.at(2);
    };

    auto eval_eq = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.empty()) { return std::nullopt; }
      for(std::size_t i = 1; i < args.size(); i++) {
        auto equal = _literal_equality(args.at(i - 1), args.at(i));
        if(!equal) { return std::nullopt; }
        if(!*equal) {
          if(args.front()->is_array()) { return std::nullopt; }
          return ctx->Bool.value(false);
        }
      }
      return ctx->Bool.value(true);
    };

    auto eval_distinct = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.empty()) { return std::nullopt; }
      for(std::size_t i = 0; i < args.size(); i++) {
        for(std::size_t j = 0; j < i; j++) {
          auto equal = _literal_equality(args.at(i), args.at(j));
          if(!equal) { return std::nullopt; }
          if(*equal) { return ctx->Bool.value(false); }
        }
      }
      if(args.front()->is_array()) { return std::nullopt; }
      return ctx->Bool.value(true);
    };

    operators.Not =
            OperatorBuilder(_context).domain({_sort}).range(_sort).involutive(true).evaluate(eval_not).build("not");

    operators.And = OperatorBuilder(_context)
                            .lambda_domain([bool_sort = _sort](const std::vector<Sort> &domain) {
                              return _same_sort_domain(domain, bool_sort, 1);
                            })
                            .range(_sort)
                            .associativity(Associativity::both)
                            .commutative()
                            .idempotent()
                            .left_neutral(_true_v)
                            .right_neutral(_true_v)
                            .absorbing(_false_v)
                            .singleton_identity()
                            .evaluate(eval_and)
                            .build("and");

    operators.Or = OperatorBuilder(_context)
                           .lambda_domain([bool_sort = _sort](const std::vector<Sort> &domain) {
                             return _same_sort_domain(domain, bool_sort, 1);
                           })
                           .range(_sort)
                           .associativity(Associativity::both)
                           .commutative()
                           .idempotent()
                           .left_neutral(_false_v)
                           .right_neutral(_false_v)
                           .absorbing(_true_v)
                           .singleton_identity()
                           .evaluate(eval_or)
                           .build("or");

    operators.Xor = OperatorBuilder(_context)
                            .lambda_domain([bool_sort = _sort](const std::vector<Sort> &domain) {
                              return _same_sort_domain(domain, bool_sort, 2);
                            })
                            .range(_sort)
                            .associativity(Associativity::both)
                            .commutative()
                            .evaluate(eval_xor)
                            .build("xor");

    operators.implies =
            OperatorBuilder(_context).domain({_sort, _sort}).range(_sort).evaluate(eval_implies).build("=>");

    operators.ite = OperatorBuilder(_context)
                            .lambda_domain([bool_sort = _sort](const std::vector<Sort> &domain) {
                              if(domain.size() != 3) { return false; }
                              if(!bool_sort->equals(domain.at(0))) { return false; }
                              return domain.at(1)->equals(domain.at(2));
                            })
                            .range_from_domain([](const std::vector<Sort> &domain) { return domain.at(1); })
                            .evaluate(eval_ite)
                            .build("ite");

    operators.distinct =
            OperatorBuilder(_context)
                    .range(_sort)
                    .lambda_domain([](const std::vector<Sort> &domain) { return _homogeneous_domain(domain, 2); })
                    .pairwise(true)
                    .evaluate(eval_distinct)
                    .build("distinct");

    operators.eq =
            OperatorBuilder(_context)
                    .range(_sort)
                    .lambda_domain([](const std::vector<Sort> &domain) { return _homogeneous_domain(domain, 2); })
                    .commutative()
                    .pairwise(true)
                    .chainable(true)
                    .evaluate(eval_eq)
                    .build("=");
  }

  Expr Context::BoolContext::constant(std::string name) const { return _context.constant(std::move(name), _sort); }

  //*-- Context::IntContext
  Context::IntContext::IntContext(Context &context) : _context(context) {
    _sort = std::make_shared<IntSort>(_context);
    _universe = std::make_shared<IntUniverse>(_sort);

    auto bool_sort = _context.Bool.sort();

    auto eval_add = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.empty()) { return std::nullopt; }
      long long total = 0;
      for(const auto &arg: args) {
        auto value = _value_to_int(arg);
        if(!value) { return std::nullopt; }
        long long next = 0;
        if(_add_overflow(total, *value, next)) { return std::nullopt; }
        total = next;
      }
      return ctx->Int.value(std::to_string(total));
    };

    auto eval_mul = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.empty()) { return std::nullopt; }
      long long total = 1;
      for(const auto &arg: args) {
        auto value = _value_to_int(arg);
        if(!value) { return std::nullopt; }
        long long next = 0;
        if(_mul_overflow(total, *value, next)) { return std::nullopt; }
        total = next;
      }
      return ctx->Int.value(std::to_string(total));
    };

    auto eval_sub = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 2) { return std::nullopt; }
      auto left = _value_to_int(args.at(0));
      auto right = _value_to_int(args.at(1));
      if(!left || !right) { return std::nullopt; }
      __int128 result = static_cast<__int128>(*left) - static_cast<__int128>(*right);
      if(result > std::numeric_limits<long long>::max() || result < std::numeric_limits<long long>::min()) {
        return std::nullopt;
      }
      return ctx->Int.value(std::to_string(static_cast<long long>(result)));
    };

    auto eval_div = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 2) { return std::nullopt; }
      auto left = _value_to_int(args.at(0));
      auto right = _value_to_int(args.at(1));
      if(!left || !right) { return std::nullopt; }
      long long quotient = 0;
      long long remainder = 0;
      if(!_div_mod_euclidean(*left, *right, quotient, remainder)) { return std::nullopt; }
      return ctx->Int.value(std::to_string(quotient));
    };

    auto eval_mod = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 2) { return std::nullopt; }
      auto left = _value_to_int(args.at(0));
      auto right = _value_to_int(args.at(1));
      if(!left || !right) { return std::nullopt; }
      long long quotient = 0;
      long long remainder = 0;
      if(!_div_mod_euclidean(*left, *right, quotient, remainder)) { return std::nullopt; }
      return ctx->Int.value(std::to_string(remainder));
    };

    auto eval_abs = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 1) { return std::nullopt; }
      auto value = _value_to_int(args.at(0));
      if(!value) { return std::nullopt; }
      if(*value == std::numeric_limits<long long>::min()) { return std::nullopt; }
      long long result = *value < 0 ? -*value : *value;
      return ctx->Int.value(std::to_string(result));
    };

    auto eval_neg = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 1) { return std::nullopt; }
      auto value = _value_to_int(args.at(0));
      if(!value) { return std::nullopt; }
      if(*value == std::numeric_limits<long long>::min()) { return std::nullopt; }
      return ctx->Int.value(std::to_string(-*value));
    };

    auto eval_lt = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 2) { return std::nullopt; }
      auto left = _value_to_int(args.at(0));
      auto right = _value_to_int(args.at(1));
      if(!left || !right) { return std::nullopt; }
      return ctx->Bool.value(*left < *right);
    };

    auto eval_le = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 2) { return std::nullopt; }
      auto left = _value_to_int(args.at(0));
      auto right = _value_to_int(args.at(1));
      if(!left || !right) { return std::nullopt; }
      return ctx->Bool.value(*left <= *right);
    };

    auto eval_gt = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 2) { return std::nullopt; }
      auto left = _value_to_int(args.at(0));
      auto right = _value_to_int(args.at(1));
      if(!left || !right) { return std::nullopt; }
      return ctx->Bool.value(*left > *right);
    };

    auto eval_ge = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 2) { return std::nullopt; }
      auto left = _value_to_int(args.at(0));
      auto right = _value_to_int(args.at(1));
      if(!left || !right) { return std::nullopt; }
      return ctx->Bool.value(*left >= *right);
    };

    auto same_int = [int_sort = _sort](const std::vector<Sort> &domain, std::size_t minimum_arity = 1) {
      return _same_sort_domain(domain, int_sort, minimum_arity);
    };

    auto range_from_first = [](const std::vector<Sort> &domain) { return domain.front(); };

    operators.add = OperatorBuilder(_context)
                            .lambda_domain(same_int)
                            .range_from_domain(range_from_first)
                            .associativity(Associativity::both)
                            .commutative()
                            .singleton_identity()
                            .evaluate(eval_add)
                            .build("+");

    operators.sub = OperatorBuilder(_context)
                            .lambda_domain([same_int](const std::vector<Sort> &domain) {
                              return domain.size() == 2 && same_int(domain);
                            })
                            .range_from_domain(range_from_first)
                            .evaluate(eval_sub)
                            .build("-");

    operators.mul = OperatorBuilder(_context)
                            .lambda_domain([same_int](const std::vector<Sort> &domain) { return same_int(domain, 2); })
                            .range_from_domain(range_from_first)
                            .associativity(Associativity::both)
                            .commutative()
                            .evaluate(eval_mul)
                            .build("*");

    operators.div = OperatorBuilder(_context)
                            .lambda_domain([same_int](const std::vector<Sort> &domain) {
                              return domain.size() == 2 && same_int(domain);
                            })
                            .range_from_domain(range_from_first)
                            .evaluate(eval_div)
                            .build("div");

    operators.mod = OperatorBuilder(_context)
                            .lambda_domain([same_int](const std::vector<Sort> &domain) {
                              return domain.size() == 2 && same_int(domain);
                            })
                            .range_from_domain(range_from_first)
                            .evaluate(eval_mod)
                            .build("mod");

    operators.abs = OperatorBuilder(_context)
                            .lambda_domain([int_sort = _sort](const std::vector<Sort> &domain) {
                              return domain.size() == 1 && int_sort->equals(domain.front());
                            })
                            .range_from_domain(range_from_first)
                            .evaluate(eval_abs)
                            .build("abs");

    operators.neg = OperatorBuilder(_context)
                            .lambda_domain([int_sort = _sort](const std::vector<Sort> &domain) {
                              return domain.size() == 1 && int_sort->equals(domain.front());
                            })
                            .range_from_domain(range_from_first)
                            .evaluate(eval_neg)
                            .build("-");

    operators.lt = OperatorBuilder(_context)
                           .lambda_domain([same_int](const std::vector<Sort> &domain) {
                             return domain.size() == 2 && same_int(domain);
                           })
                           .range(bool_sort)
                           .evaluate(eval_lt)
                           .build("<");

    operators.le = OperatorBuilder(_context)
                           .lambda_domain([same_int](const std::vector<Sort> &domain) {
                             return domain.size() == 2 && same_int(domain);
                           })
                           .range(bool_sort)
                           .evaluate(eval_le)
                           .build("<=");

    operators.gt = OperatorBuilder(_context)
                           .lambda_domain([same_int](const std::vector<Sort> &domain) {
                             return domain.size() == 2 && same_int(domain);
                           })
                           .range(bool_sort)
                           .evaluate(eval_gt)
                           .build(">");

    operators.ge = OperatorBuilder(_context)
                           .lambda_domain([same_int](const std::vector<Sort> &domain) {
                             return domain.size() == 2 && same_int(domain);
                           })
                           .range(bool_sort)
                           .evaluate(eval_ge)
                           .build(">=");
  }

  Value Context::IntContext::value(std::string value) const {
    // TODO(btwael): canonicalize
    return std::make_shared<IntValue>(std::move(value), _context);
  }

  Expr Context::IntContext::constant(std::string name) const { return _context.constant(std::move(name), _sort); }

  //*-- Context::RealContext
  Context::RealContext::RealContext(Context &context) : _context(context) {
    _sort = std::make_shared<RealSort>(_context);
    _universe = std::make_shared<RealUniverse>(_sort);

    auto eval_add = [ctx = &_context](const std::vector<Value> &values) -> std::optional<Value> {
      SmallRational result{0, 1};
      for(const auto &value: values) {
        auto operand = _value_to_real(value);
        if(!operand) { return std::nullopt; }
        auto next = _real_value(*ctx,
                                static_cast<__int128>(result.numerator) * operand->denominator +
                                        static_cast<__int128>(operand->numerator) * result.denominator,
                                static_cast<__int128>(result.denominator) * operand->denominator);
        if(!next) { return std::nullopt; }
        result = *_value_to_real(*next);
      }
      return ctx->Real.value(std::to_string(result.numerator) + "/" + std::to_string(result.denominator));
    };
    auto eval_mul = [ctx = &_context](const std::vector<Value> &values) -> std::optional<Value> {
      SmallRational result{1, 1};
      for(const auto &value: values) {
        auto operand = _value_to_real(value);
        if(!operand) { return std::nullopt; }
        auto next = _real_value(*ctx, static_cast<__int128>(result.numerator) * operand->numerator,
                                static_cast<__int128>(result.denominator) * operand->denominator);
        if(!next) { return std::nullopt; }
        result = *_value_to_real(*next);
      }
      return ctx->Real.value(std::to_string(result.numerator) + "/" + std::to_string(result.denominator));
    };
    auto eval_sub = [ctx = &_context](const std::vector<Value> &values) -> std::optional<Value> {
      auto left = _value_to_real(values.at(0));
      auto right = _value_to_real(values.at(1));
      if(!left || !right) { return std::nullopt; }
      return _real_value(*ctx,
                         static_cast<__int128>(left->numerator) * right->denominator -
                                 static_cast<__int128>(right->numerator) * left->denominator,
                         static_cast<__int128>(left->denominator) * right->denominator);
    };
    auto eval_div = [ctx = &_context](const std::vector<Value> &values) -> std::optional<Value> {
      auto left = _value_to_real(values.at(0));
      auto right = _value_to_real(values.at(1));
      if(!left || !right) { return std::nullopt; }
      return _real_value(*ctx, static_cast<__int128>(left->numerator) * right->denominator,
                         static_cast<__int128>(left->denominator) * right->numerator);
    };
    auto eval_neg = [ctx = &_context](const std::vector<Value> &values) -> std::optional<Value> {
      auto value = _value_to_real(values.at(0));
      return value ? _real_value(*ctx, -static_cast<__int128>(value->numerator), value->denominator) : std::nullopt;
    };
    auto compare = [ctx = &_context](auto predicate) {
      return [ctx, predicate](const std::vector<Value> &values) -> std::optional<Value> {
        auto left = _value_to_real(values.at(0));
        auto right = _value_to_real(values.at(1));
        if(!left || !right) { return std::nullopt; }
        return ctx->Bool.value(predicate(static_cast<__int128>(left->numerator) * right->denominator,
                                         static_cast<__int128>(right->numerator) * left->denominator));
      };
    };
    auto same_real = [real_sort = _sort](const std::vector<Sort> &domain, std::size_t minimum_arity = 1) {
      return _same_sort_domain(domain, real_sort, minimum_arity);
    };
    auto range_from_first = [](const std::vector<Sort> &domain) { return domain.front(); };

    operators.add = OperatorBuilder(_context)
                            .lambda_domain(same_real)
                            .range_from_domain(range_from_first)
                            .associativity(Associativity::both)
                            .commutative()
                            .singleton_identity()
                            .evaluate(eval_add)
                            .build("+");
    operators.sub = OperatorBuilder(_context)
                            .lambda_domain([same_real](const std::vector<Sort> &domain) {
                              return domain.size() == 2 && same_real(domain);
                            })
                            .range(_sort)
                            .evaluate(eval_sub)
                            .build("-");
    operators.mul =
            OperatorBuilder(_context)
                    .lambda_domain([same_real](const std::vector<Sort> &domain) { return same_real(domain, 2); })
                    .range(_sort)
                    .associativity(Associativity::both)
                    .commutative()
                    .evaluate(eval_mul)
                    .build("*");
    operators.div = OperatorBuilder(_context)
                            .lambda_domain([same_real](const std::vector<Sort> &domain) {
                              return domain.size() == 2 && same_real(domain);
                            })
                            .range(_sort)
                            .evaluate(eval_div)
                            .build("/");
    operators.neg =
            OperatorBuilder(_context).domain({_sort}).range(_sort).involutive(true).evaluate(eval_neg).build("-");
    operators.lt = OperatorBuilder(_context)
                           .domain({_sort, _sort})
                           .range(_context.Bool.sort())
                           .evaluate(compare(std::less<__int128>{}))
                           .build("<");
    operators.le = OperatorBuilder(_context)
                           .domain({_sort, _sort})
                           .range(_context.Bool.sort())
                           .evaluate(compare(std::less_equal<__int128>{}))
                           .build("<=");
    operators.gt = OperatorBuilder(_context)
                           .domain({_sort, _sort})
                           .range(_context.Bool.sort())
                           .evaluate(compare(std::greater<__int128>{}))
                           .build(">");
    operators.ge = OperatorBuilder(_context)
                           .domain({_sort, _sort})
                           .range(_context.Bool.sort())
                           .evaluate(compare(std::greater_equal<__int128>{}))
                           .build(">=");
    operators.to_real =
            OperatorBuilder(_context)
                    .domain({_context.Int.sort()})
                    .range(_sort)
                    .evaluate([ctx = &_context](const std::vector<Value> &values) -> std::optional<Value> {
                      auto integer = std::dynamic_pointer_cast<IntValue>(values.at(0));
                      return integer ? std::optional<Value>(ctx->Real.value(integer->value())) : std::nullopt;
                    })
                    .build("to_real");
    operators.to_int = OperatorBuilder(_context)
                               .domain({_sort})
                               .range(_context.Int.sort())
                               .evaluate([ctx = &_context](const std::vector<Value> &values) -> std::optional<Value> {
                                 auto value = _value_to_real(values.at(0));
                                 if(!value) { return std::nullopt; }
                                 auto quotient = value->numerator / value->denominator;
                                 if(value->numerator < 0 && value->numerator % value->denominator != 0) { --quotient; }
                                 return ctx->Int.value(std::to_string(quotient));
                               })
                               .build("to_int");
    operators.is_int =
            OperatorBuilder(_context)
                    .domain({_sort})
                    .range(_context.Bool.sort())
                    .evaluate([ctx = &_context](const std::vector<Value> &values) -> std::optional<Value> {
                      auto value = _value_to_real(values.at(0));
                      return value ? std::optional<Value>(ctx->Bool.value(value->numerator % value->denominator == 0))
                                   : std::nullopt;
                    })
                    .build("is_int");
  }

  Value Context::RealContext::value(std::string value) const {
    return std::make_shared<RealValue>(std::move(value), _context);
  }

  Expr Context::RealContext::constant(std::string name) const { return _context.constant(std::move(name), _sort); }

  //*-- Context::UFContext
  Context::UFContext::UFContext(Context &context) : _context(context) {}

  Sort Context::UFContext::sort(std::vector<Sort> domain, Sort range) const {
    if(!range) { throw std::invalid_argument("function range is null"); }
    if(domain.empty()) { throw std::invalid_argument("function domain is empty; use a constant instead"); }

    for(const auto &sort: domain) {
      if(!sort) { throw std::invalid_argument("function domain contains a null sort"); }
    }

    // TODO: cache UF sorts

    return std::make_shared<UFSort>(std::move(domain), std::move(range), _context);
  }

  Expr Context::UFContext::constant(std::string name, std::vector<Sort> domain, Sort range) const {
    return _context.constant(std::move(name), sort(std::move(domain), std::move(range)));
  }

  //*-- Context::ArrayContext
  Context::ArrayContext::ArrayContext(Context &context) : _context(context) {
    auto eval_select = [](const std::vector<Value> &arguments) -> std::optional<Value> {
      if(arguments.size() != 2) { return std::nullopt; }
      auto array = std::dynamic_pointer_cast<ArrayValue>(arguments.at(0));
      if(!array) { return std::nullopt; }
      return array->select(arguments.at(1));
    };

    auto eval_store = [context = &_context](const std::vector<Value> &arguments) -> std::optional<Value> {
      if(arguments.size() != 3) { return std::nullopt; }
      auto array = std::dynamic_pointer_cast<ArrayValue>(arguments.at(0));
      if(!array) { return std::nullopt; }
      auto sort = std::dynamic_pointer_cast<ArraySort>(array->sort());
      auto parameter = context->fresh_constant("$array.index", sort->index());
      auto body = context->ite(context->eq(parameter, arguments.at(1)->expr()), arguments.at(2)->expr(),
                               context->select(array->expr(), parameter));
      return _make_array_value(*context, sort, std::move(parameter), std::move(body));
    };

    operators.select = OperatorBuilder(_context)
                               .lambda_domain([](const std::vector<Sort> &domain) {
                                 if(domain.size() != 2) { return false; }
                                 auto array = std::dynamic_pointer_cast<ArraySort>(domain.at(0));
                                 return array && array->index()->equals(domain.at(1));
                               })
                               .range_from_domain([](const std::vector<Sort> &domain) {
                                 auto array = std::dynamic_pointer_cast<ArraySort>(domain.at(0));
                                 if(!array) { throw std::logic_error("select expects an array"); }
                                 return array->element();
                               })
                               .evaluate(std::move(eval_select))
                               .build("select");
    operators.store =
            OperatorBuilder(_context)
                    .lambda_domain([](const std::vector<Sort> &domain) {
                      if(domain.size() != 3) { return false; }
                      auto array = std::dynamic_pointer_cast<ArraySort>(domain.at(0));
                      return array && array->index()->equals(domain.at(1)) && array->element()->equals(domain.at(2));
                    })
                    .range_from_domain([](const std::vector<Sort> &domain) { return domain.at(0); })
                    .evaluate(std::move(eval_store))
                    .build("store");
  }

  Sort Context::ArrayContext::sort(const Sort &index, const Sort &element) const {
    if(!index) { throw std::invalid_argument("array index is null"); }
    if(!element) { throw std::invalid_argument("array element is null"); }
    if(index->is_uf_sort() || element->is_uf_sort()) {
      throw std::invalid_argument("array index and element must be first-class sorts");
    }

    // TODO: cache Array sorts

    return std::make_shared<ArraySort>(index, element, _context);
  }

  Expr Context::ArrayContext::constant(std::string name, const Sort &index, const Sort &element) const {
    return _context.constant(std::move(name), sort(index, element));
  }

  Expr Context::ArrayContext::constant(const Sort &index, Expr value) const {
    if(!value) { throw std::invalid_argument("constant array value is null"); }
    auto array_sort = std::dynamic_pointer_cast<ArraySort>(sort(index, value->sort()));

    auto found = std::ranges::find_if(_constant_operators,
                                      [&](const auto &entry) { return entry.first->equals(array_sort); });
    if(found == _constant_operators.end()) {
      auto eval_constant = [context = &_context,
                            array_sort](const std::vector<Value> &arguments) -> std::optional<Value> {
        if(arguments.size() != 1) { return std::nullopt; }
        auto parameter = context->fresh_constant("$array.index", array_sort->index());
        return _make_array_value(*context, array_sort, std::move(parameter), arguments.front()->expr());
      };
      auto op = OperatorBuilder(_context)
                        .domain({array_sort->element()})
                        .range(array_sort)
                        .evaluate(std::move(eval_constant))
                        .build("const-array");
      // TODO: make this a main operator of ArrayContext
      found = _constant_operators.emplace(_constant_operators.end(), array_sort, std::move(op));
    }
    return _context.apply(*found->second, {std::move(value)});
  }

  std::shared_ptr<ArraySort> Context::ArrayContext::constant_sort(const Operator *op) const {
    if(!op) { return nullptr; }
    auto found =
            std::ranges::find_if(_constant_operators, [op](const auto &entry) { return entry.second.get() == op; });
    return found == _constant_operators.end() ? nullptr : found->first;
  }

  //*-- Context::SizedArrayContext
  Context::SizedArrayContext::SizedArrayContext(Context &context) : _context(context) {
    operators.select =
            OperatorBuilder(_context)
                    .lambda_domain([int_sort = _context.Int.sort()](const std::vector<Sort> &domain) {
                      if(domain.size() != 3) { return false; }
                      auto array = std::dynamic_pointer_cast<SizedArraySort>(domain.at(0));
                      return array && int_sort->equals(domain.at(1)) && array->element()->equals(domain.at(2));
                    })
                    .range_from_domain([](const std::vector<Sort> &domain) {
                      auto array = std::dynamic_pointer_cast<SizedArraySort>(domain.at(0));
                      if(!array) { throw std::logic_error("SizedArray.select expects a sized array"); }
                      return array->element();
                    })
                    .evaluate([](const std::vector<Value> &arguments) -> std::optional<Value> {
                      if(arguments.size() != 3) { return std::nullopt; }
                      auto array = std::dynamic_pointer_cast<SizedArrayValue>(arguments.at(0));
                      auto index = _value_to_int(arguments.at(1));
                      if(!array || !index || *index < 0 || static_cast<unsigned long long>(*index) >= array->size()) {
                        return arguments.at(2);
                      }
                      return array->elements().at(static_cast<std::size_t>(*index));
                    })
                    .build("SizedArray.select");

    operators.store =
            OperatorBuilder(_context)
                    .lambda_domain([int_sort = _context.Int.sort()](const std::vector<Sort> &domain) {
                      if(domain.size() != 3) { return false; }
                      auto array = std::dynamic_pointer_cast<SizedArraySort>(domain.at(0));
                      return array && int_sort->equals(domain.at(1)) && array->element()->equals(domain.at(2));
                    })
                    .range_from_domain([](const std::vector<Sort> &domain) { return domain.at(0); })
                    .evaluate([context = &_context](const std::vector<Value> &arguments) -> std::optional<Value> {
                      if(arguments.size() != 3) { return std::nullopt; }
                      auto array = std::dynamic_pointer_cast<SizedArrayValue>(arguments.at(0));
                      auto index = _value_to_int(arguments.at(1));
                      if(!array || !index || *index < 0 || static_cast<unsigned long long>(*index) >= array->size()) {
                        return arguments.at(0);
                      }
                      auto elements = array->elements();
                      elements.at(static_cast<std::size_t>(*index)) = arguments.at(2);
                      return context->SizedArray.value(array->element(), std::move(elements));
                    })
                    .build("SizedArray.store");

    operators.size =
            OperatorBuilder(_context)
                    .lambda_domain([](const std::vector<Sort> &domain) {
                      return domain.size() == 1 && std::dynamic_pointer_cast<SizedArraySort>(domain.front());
                    })
                    .range(_context.Int.sort())
                    .evaluate([context = &_context](const std::vector<Value> &arguments) -> std::optional<Value> {
                      if(arguments.size() != 1) { return std::nullopt; }
                      auto array = std::dynamic_pointer_cast<SizedArrayValue>(arguments.front());
                      if(!array) { return std::nullopt; }
                      return context->Int.value(std::to_string(array->size()));
                    })
                    .build("SizedArray.size");

    auto aggregate = [ctx = &_context](const std::vector<Value> &args) -> std::optional<Value> {
      if(args.size() != 3 && args.size() != 4) { return std::nullopt; }
      auto array = std::dynamic_pointer_cast<SizedArrayValue>(args[0]);
      auto lower = _value_to_int(args[1]);
      auto upper = _value_to_int(args[2]);
      if(!array || !lower || !upper) { return std::nullopt; }

      // Intersect the interval with the array before testing for equality.
      // In particular, an out-of-bounds index never contributes to count(..., 0).
      auto first = std::max(0LL, *lower);
      auto end = std::min(*upper, static_cast<long long>(array->size()));
      if(first >= end) { return ctx->Int.value("0"); }

      std::optional<long long> target;
      if(args.size() == 4) {
        target = _value_to_int(args[3]);
        if(!target) { return std::nullopt; }
      }
      long long total = 0;
      for(auto i = first; i < end; ++i) {
        auto element = _value_to_int(array->elements()[static_cast<std::size_t>(i)]);
        if(!element) { return std::nullopt; }
        auto contribution = target ? static_cast<long long>(*element == *target) : *element;
        if(_add_overflow(total, contribution, total)) { return std::nullopt; }
      }
      return ctx->Int.value(std::to_string(total));
    };

    const auto &integer = _context.Int.sort();
    auto integers = sort(integer);
    operators.sum = OperatorBuilder(_context)
                            .domain({integers, integer, integer})
                            .range(integer)
                            .evaluate(aggregate)
                            .build("SizedArray.sum");
    operators.count = OperatorBuilder(_context)
                              .domain({integers, integer, integer, integer})
                              .range(integer)
                              .evaluate(aggregate)
                              .build("SizedArray.count");
  }

  Sort Context::SizedArrayContext::sort(const Sort &element) const {
    if(!element) { throw std::invalid_argument("sized array element is null"); }
    if(element->is_uf_sort()) { throw std::invalid_argument("sized array element must be a first-class sort"); }

    auto found =
            std::ranges::find_if(_sorts, [&](const auto &candidate) { return candidate->element()->equals(element); });
    if(found != _sorts.end()) { return *found; }

    auto result = std::make_shared<SizedArraySort>(element, _context);
    _sorts.push_back(result);
    return result;
  }

  Expr Context::SizedArrayContext::constant(std::string name, const Sort &element) const {
    return _context.constant(std::move(name), sort(element));
  }

  Value Context::SizedArrayContext::value(const Sort &element, std::vector<Value> elements) const {
    auto sized_array_sort = std::dynamic_pointer_cast<SizedArraySort>(sort(element));
    return std::make_shared<SizedArrayValue>(std::move(sized_array_sort), std::move(elements), _context);
  }

  Expr Context::SizedArrayContext::select(Expr array, Expr index, Expr fallback) const {
    if(!array) { throw std::invalid_argument("sized array select array is null"); }
    if(!index) { throw std::invalid_argument("sized array select index is null"); }
    if(!fallback) { throw std::invalid_argument("sized array select fallback is null"); }
    return _context.apply(*operators.select, {std::move(array), std::move(index), std::move(fallback)});
  }

  Expr Context::SizedArrayContext::store(Expr array, Expr index, Expr value) const {
    if(!array) { throw std::invalid_argument("sized array store array is null"); }
    if(!index) { throw std::invalid_argument("sized array store index is null"); }
    if(!value) { throw std::invalid_argument("sized array store value is null"); }
    return _context.apply(*operators.store, {std::move(array), std::move(index), std::move(value)});
  }

  Expr Context::SizedArrayContext::size(Expr array) const {
    if(!array) { throw std::invalid_argument("sized array size operand is null"); }
    return _context.apply(*operators.size, {std::move(array)});
  }

  Expr Context::SizedArrayContext::sum(Expr array, Expr lower, Expr upper) const {
    if(!array || !lower || !upper) { throw std::invalid_argument("sized array sum operand is null"); }
    return _context.apply(*operators.sum, {std::move(array), std::move(lower), std::move(upper)});
  }

  Expr Context::SizedArrayContext::count(Expr array, Expr lower, Expr upper, Expr value) const {
    if(!array || !lower || !upper || !value) { throw std::invalid_argument("sized array count operand is null"); }
    return _context.apply(*operators.count, {std::move(array), std::move(lower), std::move(upper), std::move(value)});
  }

} // namespace termface::core
