// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/value.hh"

#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

#include "termface/core/context.hh"
#include "termface/core/expr.hh"
#include "termface/core/model.hh"
#include "termface/core/printer.hh"

namespace termface::core {

  namespace {

    std::string _digits(std::string_view text) {
      if(text.empty() || text.find_first_not_of("0123456789") != std::string_view::npos) {
        throw std::invalid_argument("invalid real value");
      }
      auto first = text.find_first_not_of('0');
      return first == std::string_view::npos ? "0" : std::string(text.substr(first));
    }

    std::string _multiply_digits(std::string_view left, std::string_view right) {
      std::vector<unsigned> digits(left.size() + right.size());
      for(std::size_t i = left.size(); i-- > 0;) {
        for(std::size_t j = right.size(); j-- > 0;) {
          digits[i + j + 1] += static_cast<unsigned>(left[i] - '0') * static_cast<unsigned>(right[j] - '0');
        }
      }
      for(std::size_t i = digits.size(); i-- > 1;) {
        digits[i - 1] += digits[i] / 10;
        digits[i] %= 10;
      }
      std::string result;
      for(auto digit: digits) { result += static_cast<char>('0' + digit); }
      return _digits(result);
    }

    std::shared_ptr<UFSort> _lambda_sort(Context &context, const std::vector<Expr> &parameters, const Expr &body) {
      if(!body) { throw std::invalid_argument("lambda body is null"); }
      if(&body->context() != &context) { throw std::invalid_argument("lambda body belongs to another context"); }

      std::vector<Sort> domain;
      domain.reserve(parameters.size());
      for(const auto &parameter: parameters) {
        if(!parameter) { throw std::invalid_argument("lambda parameter is null"); }
        if(&parameter->context() != &context) {
          throw std::invalid_argument("lambda parameter belongs to another context");
        }
        if(!parameter->is_constant()) { throw std::invalid_argument("lambda parameter is not a constant"); }
        domain.push_back(parameter->sort());
      }

      return std::dynamic_pointer_cast<UFSort>(context.UF.sort(std::move(domain), body->sort()));
    }

    Expr _substitute_parameters(Context &context, const std::vector<Expr> &parameters, const Expr &body,
                                std::vector<Expr> arguments) {
      if(parameters.size() != arguments.size()) {
        throw std::logic_error("function definition does not match its direct domain");
      }

      std::unordered_map<Expr, Expr> substitutions;
      substitutions.reserve(arguments.size());
      for(std::size_t i = 0; i < arguments.size(); ++i) {
        substitutions.emplace(parameters.at(i), std::move(arguments.at(i)));
      }
      return context.substitute_free_constants(body, std::move(substitutions));
    }

    Value _evaluate_instantiation(const FunctionValue &function, std::vector<Value> arguments) {
      std::vector<Expr> expressions;
      expressions.reserve(arguments.size());
      for(auto &argument: arguments) { expressions.push_back(std::move(argument)->expr()); }

      auto result = function.context().eval(function.instantiate(std::move(expressions)));
      auto literal = std::dynamic_pointer_cast<Literal>(result);
      if(!literal) { throw ModelEvaluationError("function application did not reduce to a value"); }
      return literal->value();
    }

    std::string _print_lambda(const FunctionValue &function, const std::vector<Expr> &parameters, const Expr &body) {
      std::ostringstream out;
      Printer printer(out);
      out << "(lambda (";
      for(std::size_t i = 0; i < function.arity(); ++i) {
        if(i > 0) { out << " "; }
        out << "(";
        printer.print(parameters.at(i));
        out << " ";
        printer.print(parameters.at(i)->sort());
        out << ")";
      }
      out << ") ";

      auto current_sort = std::dynamic_pointer_cast<ArraySort>(function.range());
      auto parameter_index = function.arity();
      std::size_t dimensions = 0;
      while(current_sort && parameter_index < parameters.size()) {
        const auto &current_parameter = parameters.at(parameter_index++);
        out << "(lambda ((";
        printer.print(current_parameter);
        out << " ";
        printer.print(current_parameter->sort());
        out << ")) ";
        current_sort = std::dynamic_pointer_cast<ArraySort>(current_sort->element());
        ++dimensions;
      }
      printer.print(body);
      for(std::size_t i = 0; i <= dimensions; ++i) { out << ")"; }
      return out.str();
    }

  } // namespace

  //*-- Value
  ValueR::~ValueR() = default;

  bool ValueR::is_array() const { return false; }
  bool ValueR::is_bool() const { return false; }
  bool ValueR::is_function() const { return false; }
  bool ValueR::is_int() const { return false; }
  bool ValueR::is_real() const { return false; }
  bool ValueR::is_bit_vector() const { return false; }
  bool ValueR::is_enum() const { return false; }
  bool ValueR::is_datatype() const { return false; }
  bool ValueR::is_sized_array() const { return false; }

  Expr ValueR::expr() const {
    auto self = std::const_pointer_cast<ValueR>(shared_from_this());
    return std::make_shared<Literal>(std::move(self), _context);
  }

  //*-- BoolValue
  BoolValue::~BoolValue() = default;

  bool BoolValue::is_bool() const { return true; }
  Sort BoolValue::sort() const { return this->context().Bool.sort(); }

  bool BoolValue::equals(const Value &other) const {
    if(this == other.get()) { return true; }

    if(!other) { return false; }
    if(!other->is_bool()) { return false; }
    auto as_b = std::dynamic_pointer_cast<BoolValue>(other);

    return this->value() == as_b->value();
  }

  std::string BoolValue::to_string() const { return _value ? "true" : "false"; }

  Expr BoolValue::expr() const { return _value ? this->context().Bool.True() : this->context().Bool.False(); }

  //*-- IntValue
  IntValue::~IntValue() = default;

  bool IntValue::is_int() const { return true; }
  Sort IntValue::sort() const { return this->context().Int.sort(); }

  bool IntValue::equals(const Value &other) const {
    if(this == other.get()) { return true; }

    if(!other) { return false; }
    if(!other->is_int()) { return false; }
    auto as_i = std::dynamic_pointer_cast<IntValue>(other);

    return this->value() == as_i->value();
  }

  std::string IntValue::to_string() const { return _value; }

  //*-- RealValue
  RealValue::RealValue(std::string value, Context &context) : ValueR(context) {
    std::string_view text(value);
    if(text.starts_with('-')) {
      _negative = true;
      text.remove_prefix(1);
    }
    auto slash = text.find('/');
    auto point = text.find('.');
    if(slash != std::string_view::npos && point != std::string_view::npos) {
      throw std::invalid_argument("invalid real value");
    }
    if(slash != std::string_view::npos) {
      _numerator = _digits(text.substr(0, slash));
      _denominator = _digits(text.substr(slash + 1));
    } else if(point != std::string_view::npos) {
      auto whole = text.substr(0, point);
      auto fraction = text.substr(point + 1);
      _digits(whole);
      _digits(fraction);
      _numerator = _digits(std::string(whole) + std::string(fraction));
      _denominator = "1" + std::string(fraction.size(), '0');
    } else {
      _numerator = _digits(text);
      _denominator = "1";
    }
    if(_denominator == "0") { throw std::invalid_argument("real denominator is zero"); }
    if(_numerator == "0") { _negative = false; }
  }

  RealValue::~RealValue() = default;

  bool RealValue::is_real() const { return true; }
  Sort RealValue::sort() const { return context().Real.sort(); }

  bool RealValue::equals(const Value &other) const {
    auto real = std::dynamic_pointer_cast<RealValue>(other);
    return real && _negative == real->_negative &&
           _multiply_digits(_numerator, real->_denominator) ==
                   _multiply_digits(real->_numerator, _denominator);
  }

  std::string RealValue::to_string() const {
    auto numerator = _numerator + ".0";
    if(_negative) { numerator = "(- " + numerator + ")"; }
    if(_denominator == "1") { return numerator; }
    return "(/ " + numerator + " " + _denominator + ".0)";
  }

  //*-- BitVecValue
  BitVecValue::BitVecValue(std::shared_ptr<BitVecSort> sort, std::string bits, Context &context)
      : ValueR(context), _sort(std::move(sort)), _bits(std::move(bits)) {
    if(!_sort || &_sort->context() != &context || _bits.size() != _sort->width() ||
       _bits.find_first_not_of("01") != std::string::npos) {
      throw std::invalid_argument("invalid bit-vector value");
    }
  }

  BitVecValue::~BitVecValue() = default;

  bool BitVecValue::is_bit_vector() const { return true; }

  Sort BitVecValue::sort() const { return _sort; }

  bool BitVecValue::equals(const Value &other) const {
    auto value = std::dynamic_pointer_cast<BitVecValue>(other);
    return value && _sort->equals(value->_sort) && _bits == value->_bits;
  }

  std::string BitVecValue::to_string() const { return "#b" + _bits; }

  //*-- EnumValue
  EnumValue::EnumValue(std::shared_ptr<EnumSort> sort, std::size_t index, Context &context)
      : ValueR(context), _sort(std::move(sort)), _index(index) {
    if(!_sort) { throw std::invalid_argument("enum sort is null"); }
    if(&_sort->context() != &context) { throw std::invalid_argument("enum sort belongs to another context"); }
    if(_index >= _sort->members().size()) { throw std::invalid_argument("enum member index is out of bounds"); }
  }

  EnumValue::~EnumValue() = default;

  const std::string &EnumValue::member() const { return _sort->members().at(_index); }

  bool EnumValue::is_enum() const { return true; }

  Sort EnumValue::sort() const { return _sort; }

  bool EnumValue::equals(const Value &other) const {
    if(this == other.get()) { return true; }
    auto value = std::dynamic_pointer_cast<EnumValue>(other);
    return value && _sort->equals(value->_sort) && _index == value->_index;
  }

  std::string EnumValue::to_string() const { return member(); }

  //*-- DatatypeValue
  DatatypeValue::DatatypeValue(std::shared_ptr<DatatypeSort> sort, std::size_t constructor, std::vector<Value> fields,
                               Context &context)
      : ValueR(context), _sort(std::move(sort)), _constructor(constructor), _fields(std::move(fields)) {
    if(!_sort || !_sort->is_complete() || &_sort->context() != &context ||
       _constructor >= _sort->constructors().size()) {
      throw std::invalid_argument("invalid datatype value");
    }
    const auto &signature = _sort->constructors().at(_constructor).fields;
    if(signature.size() != _fields.size()) { throw std::invalid_argument("datatype field count does not match"); }
    for(std::size_t i = 0; i < _fields.size(); ++i) {
      if(!_fields[i] || !signature[i].sort->equals(_fields[i]->sort())) {
        throw std::invalid_argument("datatype field sort does not match");
      }
    }
  }

  DatatypeValue::~DatatypeValue() = default;

  bool DatatypeValue::is_datatype() const { return true; }

  Sort DatatypeValue::sort() const { return _sort; }

  bool DatatypeValue::equals(const Value &other) const {
    auto value = std::dynamic_pointer_cast<DatatypeValue>(other);
    if(!value || _sort != value->_sort || _constructor != value->_constructor) { return false; }
    for(std::size_t i = 0; i < _fields.size(); ++i) {
      if(!_fields[i]->equals(value->_fields[i])) { return false; }
    }
    return true;
  }

  std::string DatatypeValue::to_string() const {
    std::string result = _sort->constructors().at(_constructor).name;
    if(_fields.empty()) { return result; }
    result.insert(result.begin(), '(');
    for(const auto &field: _fields) { result += " " + field->to_string(); }
    return result + ")";
  }

  //*-- SizedArrayValue
  SizedArrayValue::SizedArrayValue(std::shared_ptr<SizedArraySort> sort, std::vector<Value> elements,
                                   Context &context)
      : ValueR(context), _sort(std::move(sort)), _elements(std::move(elements)) {
    if(!_sort) { throw std::invalid_argument("sized array sort is null"); }
    if(&_sort->context() != &context) { throw std::invalid_argument("sized array sort belongs to another context"); }
    for(const auto &element: _elements) {
      if(!element) { throw std::invalid_argument("sized array contains a null element"); }
      if(!_sort->element()->equals(element->sort())) {
        throw std::invalid_argument("sized array element has the wrong sort");
      }
    }
  }

  SizedArrayValue::~SizedArrayValue() = default;

  bool SizedArrayValue::is_sized_array() const { return true; }

  Sort SizedArrayValue::sort() const { return _sort; }

  bool SizedArrayValue::equals(const Value &other) const {
    if(this == other.get()) { return true; }
    auto array = std::dynamic_pointer_cast<SizedArrayValue>(other);
    if(!array || !_sort->equals(array->_sort) || _elements.size() != array->_elements.size()) { return false; }
    for(std::size_t i = 0; i < _elements.size(); ++i) {
      if(!_elements.at(i)->equals(array->_elements.at(i))) { return false; }
    }
    return true;
  }

  std::string SizedArrayValue::to_string() const {
    std::ostringstream out;
    out << "(SizedArray.value";
    for(const auto &element: _elements) { out << " " << element->to_string(); }
    out << ")";
    return out.str();
  }

  //*-- FunctionValue
  FunctionValue::FunctionValue(Context &context, std::shared_ptr<UFSort> sort)
      : ValueR(context), _sort(std::move(sort)) {
    if(!_sort) { throw std::invalid_argument("function sort is null"); }
  }

  FunctionValue::~FunctionValue() = default;

  const std::vector<Sort> &FunctionValue::domain() const { return _sort->domain(); }

  const Sort &FunctionValue::range() const { return _sort->range(); }

  bool FunctionValue::is_function() const { return true; }

  Sort FunctionValue::sort() const { return _sort; }

  Expr FunctionValue::instantiate(std::vector<Expr> arguments) const {
    if(arguments.size() != domain().size()) {
      throw std::invalid_argument("argument count does not match function domain");
    }
    for(std::size_t i = 0; i < arguments.size(); ++i) {
      if(!arguments.at(i)) { throw std::invalid_argument("function argument is null"); }
      if(!domain().at(i)->equals(arguments.at(i)->sort())) {
        throw std::invalid_argument("argument sort does not match function domain");
      }
    }
    return _instantiate(std::move(arguments));
  }

  Value FunctionValue::apply(std::vector<Value> arguments) const {
    if(arguments.size() != domain().size()) {
      throw std::invalid_argument("argument count does not match function domain");
    }
    for(std::size_t i = 0; i < arguments.size(); ++i) {
      if(!arguments.at(i)) { throw std::invalid_argument("function argument is null"); }
      if(!domain().at(i)->equals(arguments.at(i)->sort())) {
        throw std::invalid_argument("argument sort does not match function domain");
      }
    }
    return _apply(std::move(arguments));
  }

  //*-- LambdaFunctionValue
  LambdaFunctionValue::LambdaFunctionValue(std::vector<Expr> parameters, Expr body, Context &context)
      : FunctionValue(context, _lambda_sort(context, parameters, body)), _parameters(std::move(parameters)),
        _body(std::move(body)) {}

  LambdaFunctionValue::~LambdaFunctionValue() = default;

  Expr LambdaFunctionValue::_instantiate(std::vector<Expr> arguments) const {
    return _substitute_parameters(context(), _parameters, _body, std::move(arguments));
  }

  Value LambdaFunctionValue::_apply(std::vector<Value> arguments) const {
    return _evaluate_instantiation(*this, std::move(arguments));
  }

  bool LambdaFunctionValue::equals(const Value &other) const {
    if(this == other.get()) { return true; }
    auto function = std::dynamic_pointer_cast<LambdaFunctionValue>(other);
    if(!function || !sort()->equals(function->sort()) || _parameters.size() != function->_parameters.size()) {
      return false;
    }
    for(std::size_t i = 0; i < _parameters.size(); ++i) {
      if(!_parameters.at(i)->sy_equals(function->_parameters.at(i))) { return false; }
    }
    return _body->sy_equals(function->_body);
  }

  std::string LambdaFunctionValue::to_string() const { return _print_lambda(*this, _parameters, _body); }

  //*-- ModelFunctionValue
  ModelFunctionValue::ModelFunctionValue(Context &context, std::shared_ptr<const ModelState> state, InterpretationId id,
                                         std::shared_ptr<UFSort> sort)
      : FunctionValue(context, std::move(sort)), _state(std::move(state)), _id(id) {
    if(!_state) { throw std::invalid_argument("function model state is null"); }
  }

  ModelFunctionValue::~ModelFunctionValue() = default;

  const std::vector<Expr> &ModelFunctionValue::parameters() const {
    return _state->interpretation(_id).definition.parameters;
  }

  const Expr &ModelFunctionValue::body() const { return _state->interpretation(_id).definition.body; }

  Expr ModelFunctionValue::_instantiate(std::vector<Expr> arguments) const {
    return _state->instantiate(_id, std::move(arguments));
  }

  Value ModelFunctionValue::_apply(std::vector<Value> arguments) const {
    return _state->apply(_id, std::move(arguments));
  }

  bool ModelFunctionValue::equals(const Value &other) const {
    if(this == other.get()) { return true; }
    auto function = std::dynamic_pointer_cast<ModelFunctionValue>(other);
    return function && _state.get() == function->_state.get() && _id == function->_id;
  }

  std::string ModelFunctionValue::to_string() const { return _print_lambda(*this, parameters(), body()); }

  //*-- ArrayValue
  ArrayValue::ArrayValue(Context &context, std::shared_ptr<const ModelState> state, InterpretationId id,
                         std::shared_ptr<ArraySort> sort, std::vector<Value> captured)
      : ValueR(context), _state(std::move(state)), _id(id), _sort(std::move(sort)), _captured(std::move(captured)) {
    if(!_state) { throw std::invalid_argument("array model state is null"); }
    if(!_sort) { throw std::invalid_argument("array sort is null"); }
  }

  ArrayValue::~ArrayValue() = default;

  const Sort &ArrayValue::index() const { return _sort->index(); }

  const Sort &ArrayValue::element() const { return _sort->element(); }

  bool ArrayValue::is_array() const { return true; }

  Sort ArrayValue::sort() const { return _sort; }

  Value ArrayValue::select(Value index) const {
    if(!index) { throw std::invalid_argument("array index is null"); }
    if(!_sort->index()->equals(index->sort())) { throw std::invalid_argument("array index has the wrong sort"); }

    auto arguments = _captured;
    arguments.push_back(std::move(index));
    return _state->apply(_id, std::move(arguments));
  }

  Expr ArrayValue::select(Expr index) const {
    if(!index || !_sort->index()->equals(index->sort())) {
      throw std::invalid_argument("array index has the wrong sort");
    }
    std::vector<Expr> arguments;
    for(const auto &captured: _captured) { arguments.push_back(captured->expr()); }
    arguments.push_back(std::move(index));
    return _state->instantiate(_id, std::move(arguments));
  }

  bool ArrayValue::equals(const Value &other) const {
    if(this == other.get()) { return true; }
    if(!other || !other->is_array()) { return false; }

    auto array = std::dynamic_pointer_cast<ArrayValue>(other);
    if(!array || _state.get() != array->_state.get() || _id != array->_id ||
       _captured.size() != array->_captured.size()) {
      return false;
    }
    for(std::size_t i = 0; i < _captured.size(); ++i) {
      if(!_captured.at(i)->equals(array->_captured.at(i))) { return false; }
    }
    return true;
  }

  //*-- LambdaArrayValue
  LambdaArrayValue::LambdaArrayValue(Context &context, std::shared_ptr<const ModelState> state, InterpretationId id,
                                     std::shared_ptr<ArraySort> sort, std::vector<Value> captured)
      : ArrayValue(context, std::move(state), id, std::move(sort), std::move(captured)) {}

  LambdaArrayValue::~LambdaArrayValue() = default;

  const Expr &LambdaArrayValue::parameter() const {
    return state()->interpretation(id()).definition.parameters.at(captured().size());
  }

  const Expr &LambdaArrayValue::body() const { return state()->interpretation(id()).definition.body; }

  std::string LambdaArrayValue::to_string() const {
    std::ostringstream out;
    Printer printer(out);
    auto current_sort = std::dynamic_pointer_cast<ArraySort>(sort());
    auto parameter_index = captured().size();
    std::size_t dimensions = 0;
    const auto &parameters = state()->interpretation(id()).definition.parameters;
    while(current_sort && parameter_index < parameters.size()) {
      const auto &current_parameter = parameters.at(parameter_index++);
      out << "(lambda ((";
      printer.print(current_parameter);
      out << " ";
      printer.print(current_parameter->sort());
      out << ")) ";
      current_sort = std::dynamic_pointer_cast<ArraySort>(current_sort->element());
      ++dimensions;
    }
    printer.print(body());
    for(std::size_t i = 0; i < dimensions; ++i) { out << ")"; }
    return out.str();
  }

} // namespace termface::core
