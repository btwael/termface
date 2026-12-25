// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "expr_encoder.hh"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "termface/core/context.hh"
#include "termface/core/model.hh"

namespace termface::solvers::z3 {

  namespace {

    void _require_arity(const core::Operator &op, const std::vector<::z3::expr> &arguments, std::size_t expected) {
      if(arguments.size() != expected) {
        throw std::logic_error(op.name() + " expects " + std::to_string(expected) + " argument(s)");
      }
    }

    ::z3::expr_vector _to_expr_vector(::z3::context &context, const std::vector<::z3::expr> &expressions) {
      ::z3::expr_vector result(context);
      for(const auto &expression: expressions) { result.push_back(expression); }
      return result;
    }

  } // namespace

  //*-- ExprEncoder
  ExprEncoder::ExprEncoder(core::Context &context, ::z3::context &z3_context)
      : _context(context), _z3_context(z3_context) {}

  ::z3::sort ExprEncoder::encode(const core::Sort &sort) {
    if(!sort) { throw std::invalid_argument("sort is null"); }

    if(std::dynamic_pointer_cast<core::BoolSort>(sort)) { return _z3_context.bool_sort(); }
    if(std::dynamic_pointer_cast<core::IntSort>(sort)) { return _z3_context.int_sort(); }
    if(std::dynamic_pointer_cast<core::RealSort>(sort)) { return _z3_context.real_sort(); }
    if(auto bit_vector = std::dynamic_pointer_cast<core::BitVecSort>(sort)) {
      return _z3_context.bv_sort(bit_vector->width());
    }
    if(auto enumeration = std::dynamic_pointer_cast<core::EnumSort>(sort)) { return _encode_enum(enumeration).sort; }
    if(auto datatype = std::dynamic_pointer_cast<core::DatatypeSort>(sort)) { return _encode_datatype(datatype).sort; }
    if(auto array = std::dynamic_pointer_cast<core::ArraySort>(sort)) {
      return _z3_context.array_sort(encode(array->index()), encode(array->element()));
    }
    if(auto array = std::dynamic_pointer_cast<core::SizedArraySort>(sort)) { return _encode_sized_array(array).sort; }
    if(std::dynamic_pointer_cast<core::UFSort>(sort)) {
      throw std::logic_error("function signatures are not first-class Z3 sorts");
    }

    throw std::logic_error("unsupported sort for Z3 encoding");
  }

  ::z3::expr ExprEncoder::encode(const core::Expr &expr) {
    auto encoded = _encode_raw(expr);
    return _normalize(encoded, expr->sort());
  }

  ::z3::expr ExprEncoder::_encode_raw(const core::Expr &expr) {
    if(!expr) { throw std::invalid_argument("expression is null"); }

    auto constant = std::dynamic_pointer_cast<core::Constant>(expr);
    bool is_bound = constant && _lookup_bound(*constant);
    auto result = [&]() -> ::z3::expr {
      if(constant) { return _encode_constant(*constant); }
      if(auto literal = std::dynamic_pointer_cast<core::Literal>(expr)) { return _encode_literal(*literal); }
      if(auto application = std::dynamic_pointer_cast<core::OpAppExpr>(expr)) {
        return _encode_operator_application(*application);
      }
      if(auto application = std::dynamic_pointer_cast<core::UFAppExpr>(expr)) {
        return _encode_function_application(*application);
      }
      if(auto quantified = std::dynamic_pointer_cast<core::QuantifiedExpr>(expr)) {
        return _encode_quantified(*quantified);
      }
      throw std::logic_error("unsupported expression for Z3 encoding");
    }();

    if(!is_bound) {
      _record_well_formed(result, expr->sort(), constant != nullptr);
      if(constant) { _original_constants.emplace(result.id(), expr); }
    }
    return result;
  }

  ::z3::expr ExprEncoder::encode_formula(const core::Expr &expr) {
    if(!expr) { throw std::invalid_argument("formula is null"); }
    if(!expr->sort()->equals(_context.Bool.sort())) { throw std::invalid_argument("formula must be Bool"); }

    _constraint_scopes.emplace_back();
    ::z3::expr encoded = _z3_context.bool_val(false);
    try {
      encoded = encode(expr);
    } catch(...) {
      _constraint_scopes.pop_back();
      throw;
    }
    auto constraints = std::move(_constraint_scopes.back().constraints);
    _constraint_scopes.pop_back();
    return _with_constraints(encoded, constraints);
  }

  ::z3::expr ExprEncoder::encode_symbol(const core::Constant &constant) { return _encode_constant(constant); }

  ::z3::expr ExprEncoder::_encode_constant(const core::Constant &constant) {
    if(const auto *bound = _lookup_bound(constant)) { return *bound; }
    if(constant.sort()->is_uf_sort()) { throw std::logic_error("cannot encode an unapplied function"); }

    auto cached = _constant_cache.find(&constant);
    if(cached != _constant_cache.end()) { return cached->second; }

    auto encoded = _z3_context.constant(constant.name().c_str(), encode(constant.sort()));
    _constant_cache.emplace(&constant, encoded);
    return encoded;
  }

  ::z3::expr ExprEncoder::_encode_literal(const core::Literal &literal) {
    const auto &value = literal.value();

    if(auto boolean = std::dynamic_pointer_cast<core::BoolValue>(value)) {
      return _z3_context.bool_val(boolean->value());
    }
    if(auto integer = std::dynamic_pointer_cast<core::IntValue>(value)) {
      const auto &text = integer->value();
      if(text.starts_with("(-") && text.ends_with(')')) {
        return -_z3_context.int_val(text.substr(2, text.size() - 3).c_str());
      }
      return _z3_context.int_val(text.c_str());
    }
    if(auto real = std::dynamic_pointer_cast<core::RealValue>(value)) {
      auto rational = real->numerator() + "/" + real->denominator();
      return _z3_context.real_val(rational.c_str());
    }
    if(auto bit_vector = std::dynamic_pointer_cast<core::BitVecValue>(value)) {
      auto bits = bit_vector->bits();
      std::string decimal = "0";
      for(char bit: bits) {
        unsigned carry = static_cast<unsigned>(bit - '0');
        for(auto digit = decimal.rbegin(); digit != decimal.rend(); ++digit) {
          unsigned next = static_cast<unsigned>(*digit - '0') * 2 + carry;
          *digit = static_cast<char>('0' + next % 10);
          carry = next / 10;
        }
        if(carry != 0) { decimal.insert(decimal.begin(), static_cast<char>('0' + carry)); }
      }
      return _z3_context.bv_val(decimal.c_str(), static_cast<unsigned>(bits.size()));
    }
    if(auto enumeration = std::dynamic_pointer_cast<core::EnumValue>(value)) {
      const auto &encoded = _encode_enum(enumeration->enum_sort());
      return encoded.members.at(enumeration->index())();
    }
    if(auto datatype = std::dynamic_pointer_cast<core::DatatypeValue>(value)) {
      const auto &encoded = _encode_datatype(datatype->datatype_sort());
      ::z3::expr_vector fields(_z3_context);
      for(const auto &field: datatype->fields()) { fields.push_back(encode(field->expr())); }
      return encoded.constructors.at(datatype->constructor())(fields);
    }
    if(auto array = std::dynamic_pointer_cast<core::ArrayValue>(value)) {
      // Reify the saved interpretation, including its closed dependencies. A
      // fresh array constant here would lose the concrete counterexample's data.
      auto index = _context.fresh_constant("!array.index", array->index());
      auto body = array->select(index);
      auto encoded_index = encode(index);
      return ::z3::lambda(encoded_index, encode(body));
    }
    if(auto array = std::dynamic_pointer_cast<core::SizedArrayValue>(value)) {
      auto sort = std::dynamic_pointer_cast<core::SizedArraySort>(array->sort());
      const auto &encoded = _encode_sized_array(sort);

      ::z3::expr data = array->elements().empty()
                                ? ::z3::expr(_z3_context, Z3_mk_fresh_const(_z3_context, "termface.sized_array.default",
                                                                            encode(sort->element())))
                                : encode(array->elements().front()->expr());
      data = ::z3::const_array(_z3_context.int_sort(), data);
      for(std::size_t i = 0; i < array->elements().size(); ++i) {
        data = ::z3::store(data, _z3_context.int_val(static_cast<uint64_t>(i)),
                           encode(array->elements().at(i)->expr()));
      }
      return encoded.constructor(data, _z3_context.int_val(static_cast<uint64_t>(array->size())));
    }

    throw std::logic_error("unsupported literal value for Z3 encoding");
  }

  ::z3::expr ExprEncoder::_encode_operator_application(const core::OpAppExpr &application) {
    const auto &arrays = _context.SizedArray.operators;
    if(application.$operator() == arrays.sum.get()) { return _encode_aggregate(application, false); }
    if(application.$operator() == arrays.count.get()) { return _encode_aggregate(application, true); }

    std::vector<::z3::expr> arguments;
    arguments.reserve(application.arguments().size());
    for(const auto &argument: application.arguments()) { arguments.push_back(encode(argument)); }

    if(auto array_sort = _context.Array.constant_sort(application.$operator())) {
      _require_arity(*application.$operator(), arguments, 1);
      return ::z3::const_array(encode(array_sort->index()), arguments.front());
    }
    if(application.$operator() == _context.Bool.operators.eq.get()) {
      if(arguments.empty()) { throw std::logic_error("= expects at least one argument"); }
      if(arguments.size() == 1) { return _z3_context.bool_val(true); }

      std::vector<::z3::expr> equalities;
      equalities.reserve(arguments.size() - 1);
      const auto &sort = application.arguments().front()->sort();
      for(std::size_t i = 1; i < arguments.size(); ++i) {
        equalities.push_back(_equal(arguments.at(i - 1), arguments.at(i), sort));
      }
      return ::z3::mk_and(_to_expr_vector(_z3_context, equalities));
    }
    if(application.$operator() == _context.Bool.operators.distinct.get()) {
      if(arguments.empty()) { throw std::logic_error("distinct expects at least one argument"); }
      if(arguments.size() == 1) { return _z3_context.bool_val(true); }

      std::vector<::z3::expr> inequalities;
      const auto &sort = application.arguments().front()->sort();
      inequalities.reserve(arguments.size() * (arguments.size() - 1) / 2);
      for(std::size_t i = 0; i < arguments.size(); ++i) {
        for(std::size_t j = 0; j < i; ++j) { inequalities.push_back(!_equal(arguments.at(i), arguments.at(j), sort)); }
      }
      return ::z3::mk_and(_to_expr_vector(_z3_context, inequalities));
    }
    return _apply_operator(*application.$operator(), arguments);
  }

  const ::z3::func_decl &ExprEncoder::_prefix_function(bool count) {
    // Definitions belong to the Z3 context and survive solver pop and reset.
    auto &cached = count ? _count_prefix : _sum_prefix;
    if(cached) { return *cached; }
    auto integer = _z3_context.int_sort();
    ::z3::sort domain[] = {_z3_context.array_sort(integer, integer), integer, integer};
    auto name = count ? "termface.SizedArray.count.prefix" : "termface.SizedArray.sum.prefix";
    auto prefix = _z3_context.recfun(name, count ? 3 : 2, domain, integer);
    auto data = _z3_context.constant("data", domain[0]);
    auto end = _z3_context.int_const("end");
    ::z3::expr_vector parameters(_z3_context);
    parameters.push_back(data);
    parameters.push_back(end);
    auto contribution = ::z3::select(data, end - 1);
    auto zero = _z3_context.int_val(0);
    if(count) {
      auto target = _z3_context.int_const("target");
      parameters.push_back(target);
      contribution = ::z3::ite(contribution == target, _z3_context.int_val(1), zero);
    }
    auto previous = count ? prefix(data, end - 1, parameters[2]) : prefix(data, end - 1);
    _z3_context.recdef(prefix, parameters, ::z3::ite(end <= 0, zero, previous + contribution));
    cached = std::move(prefix);
    return *cached;
  }

  ::z3::expr ExprEncoder::_encode_aggregate(const core::OpAppExpr &application, bool count) {
    const auto &args = application.arguments();
    auto array = args.at(0);
    std::vector<std::shared_ptr<core::OpAppExpr>> writes;
    while(auto write = std::dynamic_pointer_cast<core::OpAppExpr>(array)) {
      if(write->$operator() != _context.SizedArray.operators.store.get()) { break; }
      writes.push_back(write);
      array = write->arguments()[0];
    }

    // Clipping makes the raw array tail unobservable. Avoid passing an array
    // normalization lambda to the recursive function, especially under binders.
    auto raw = _encode_raw(array);
    auto sort = std::dynamic_pointer_cast<core::SizedArraySort>(array->sort());
    if(!sort || !sort->element()->is_int()) { throw std::logic_error("aggregate expects a sized array of Int"); }
    const auto &encoded = _encode_sized_array(sort);
    auto data = encoded.data(raw);
    auto size = encoded.size(raw);
    auto zero = _z3_context.int_val(0);
    auto clip = [&](const ::z3::expr &bound) {
      return ::z3::ite(bound <= 0, zero, ::z3::ite(bound < size, bound, size));
    };
    auto lower = encode(args.at(1));
    auto upper = encode(args.at(2));
    auto target = count ? encode(args.at(3)) : zero;
    const auto &function = _prefix_function(count);
    auto prefix = [&](const ::z3::expr &end) { return count ? function(data, end, target) : function(data, end); };
    auto from_zero = ::z3::eq(lower, zero);
    auto first = from_zero ? zero : clip(lower);
    auto last = clip(upper);
    auto total = from_zero ? prefix(last) : ::z3::ite(first < last, prefix(last) - prefix(first), zero);

    // Apply each write once, in program order. The guard excludes invalid
    // indices and each delta reads the element left by all preceding writes.
    auto contribution = [&](const ::z3::expr &value) {
      return count ? ::z3::ite(value == target, _z3_context.int_val(1), zero) : value;
    };
    for(auto it = writes.rbegin(); it != writes.rend(); ++it) {
      const auto &operands = (*it)->arguments();
      auto index = encode(operands[1]);
      auto value = encode(operands[2]);
      auto delta = contribution(value) - contribution(::z3::select(data, index));
      total = total + ::z3::ite(first <= index && index < last, delta, zero);
      data = ::z3::store(data, index, value);
    }
    return total;
  }

  ::z3::expr ExprEncoder::_encode_function_application(const core::UFAppExpr &application) {
    auto function = std::dynamic_pointer_cast<core::Constant>(application.uf());
    if(!function) { throw std::logic_error("function application requires a constant symbol"); }

    auto function_sort = std::dynamic_pointer_cast<core::UFSort>(function->sort());
    if(!function_sort) { throw std::logic_error("function expression does not have UFSort"); }

    ::z3::expr_vector arguments(_z3_context);
    for(const auto &argument: application.arguments()) { arguments.push_back(encode(argument)); }
    auto declaration = encode_function(*function, *function_sort);
    _original_functions.emplace(declaration.id(), application.uf());
    return declaration(arguments);
  }

  ::z3::expr ExprEncoder::_encode_quantified(const core::QuantifiedExpr &quantified) {
    BoundScopeGuard scope(*this);
    ::z3::expr_vector variables(_z3_context);
    std::vector<::z3::expr> variable_constraints;

    for(const auto &variable: quantified.variables()) {
      auto constant = std::dynamic_pointer_cast<core::Constant>(variable);
      if(!constant) { throw std::logic_error("quantifier variable is not a constant"); }

      auto name = "tf.bound!" + std::to_string(_bound_counter++);
      auto encoded = _z3_context.constant(name.c_str(), encode(constant->sort()));
      _bound_scopes.back().emplace(constant.get(), encoded);
      variables.push_back(encoded);
      if(_requires_well_formed(constant->sort())) {
        variable_constraints.push_back(_well_formed(encoded, constant->sort()));
      }
    }

    _constraint_scopes.emplace_back();
    ::z3::expr body = _z3_context.bool_val(false);
    try {
      body = encode(quantified.formula());
    } catch(...) {
      _constraint_scopes.pop_back();
      throw;
    }
    auto body_constraints = std::move(_constraint_scopes.back().constraints);
    _constraint_scopes.pop_back();
    body = _with_constraints(body, body_constraints);

    if(quantified.quantifier() == core::Quantifier::forall) {
      auto guard = _with_constraints(_z3_context.bool_val(true), variable_constraints);
      return ::z3::forall(variables, ::z3::implies(guard, body));
    }
    return ::z3::exists(variables, _with_constraints(body, variable_constraints));
  }

  ::z3::func_decl ExprEncoder::encode_function(const core::Constant &function, const core::UFSort &sort) {
    auto cached = _function_cache.find(&function);
    if(cached != _function_cache.end()) { return cached->second; }

    ::z3::sort_vector domain(_z3_context);
    for(const auto &domain_sort: sort.domain()) { domain.push_back(encode(domain_sort)); }

    auto encoded = _z3_context.function(function.name().c_str(), domain, encode(sort.range()));
    _function_cache.emplace(&function, encoded);
    return encoded;
  }

  std::shared_ptr<core::EnumSort> ExprEncoder::enum_sort(const ::z3::sort &sort) const {
    for(const auto &[_, enumeration]: _enum_cache) {
      if(enumeration.sort.id() == sort.id()) { return enumeration.original; }
    }
    return {};
  }

  std::size_t ExprEncoder::enum_member_index(const ::z3::expr &value, const std::shared_ptr<core::EnumSort> &sort) {
    if(!sort) { throw std::invalid_argument("enum sort is null"); }
    const auto &enumeration = _encode_enum(sort);
    if(!value.is_app() || value.num_args() != 0 || value.get_sort().id() != enumeration.sort.id()) {
      throw core::ModelEvaluationError("Z3 returned a non-enum value");
    }
    for(std::size_t i = 0; i < enumeration.members.size(); ++i) {
      if(value.decl().id() == enumeration.members.at(i).id()) { return i; }
    }
    throw core::ModelEvaluationError("Z3 returned an unknown enum member: " + value.to_string());
  }

  std::shared_ptr<core::DatatypeSort> ExprEncoder::datatype_sort(const ::z3::sort &sort) const {
    auto found = _datatype_sort_ids.find(sort.id());
    return found == _datatype_sort_ids.end() ? nullptr : found->second;
  }

  const ExprEncoder::DatatypeOperation *ExprEncoder::datatype_operation(const ::z3::func_decl &declaration) const {
    auto found = _datatype_operations.find(declaration.id());
    return found == _datatype_operations.end() ? nullptr : &found->second;
  }

  std::shared_ptr<core::SizedArraySort> ExprEncoder::sized_array_sort(const ::z3::sort &sort) const {
    for(const auto &[_, array]: _sized_array_cache) {
      if(array.sort.id() == sort.id()) { return array.original; }
    }
    return {};
  }

  ::z3::expr ExprEncoder::sized_array_data(const ::z3::expr &value, const std::shared_ptr<core::SizedArraySort> &sort) {
    if(!sort) { throw std::invalid_argument("sized array sort is null"); }
    return _encode_sized_array(sort).data(value);
  }

  ::z3::expr ExprEncoder::sized_array_size(const ::z3::expr &value, const std::shared_ptr<core::SizedArraySort> &sort) {
    if(!sort) { throw std::invalid_argument("sized array sort is null"); }
    return _encode_sized_array(sort).size(value);
  }

  core::Expr ExprEncoder::original_constant(const ::z3::expr &constant) const {
    auto found = _original_constants.find(constant.id());
    return found == _original_constants.end() ? core::Expr{} : found->second;
  }

  core::Expr ExprEncoder::original_function(const ::z3::func_decl &function) const {
    auto found = _original_functions.find(function.id());
    return found == _original_functions.end() ? core::Expr{} : found->second;
  }

  const ExprEncoder::EncodedEnum &ExprEncoder::_encode_enum(const std::shared_ptr<core::EnumSort> &sort) {
    auto cached = _enum_cache.find(sort.get());
    if(cached != _enum_cache.end()) { return cached->second; }

    std::vector<const char *> names;
    names.reserve(sort->members().size());
    for(const auto &member: sort->members()) { names.push_back(member.c_str()); }

    ::z3::func_decl_vector members(_z3_context);
    ::z3::func_decl_vector recognizers(_z3_context);
    auto encoded_sort = _z3_context.enumeration_sort(sort->name().c_str(), static_cast<unsigned>(names.size()),
                                                     names.data(), members, recognizers);

    std::vector<::z3::func_decl> encoded_members;
    encoded_members.reserve(members.size());
    for(unsigned i = 0; i < members.size(); ++i) { encoded_members.push_back(members[i]); }

    auto [entry, _] =
            _enum_cache.emplace(sort.get(), EncodedEnum{sort, std::move(encoded_sort), std::move(encoded_members)});
    return entry->second;
  }

  const ExprEncoder::EncodedDatatype &ExprEncoder::_encode_datatype(const std::shared_ptr<core::DatatypeSort> &sort) {
    if(auto found = _datatype_cache.find(sort.get()); found != _datatype_cache.end()) { return found->second; }
    if(!sort->is_complete()) { throw std::logic_error("datatype sort is not built"); }
    std::vector<std::shared_ptr<core::DatatypeSort>> group;
    for(const auto &member: sort->group()) {
      auto locked = member.lock();
      if(!locked) { throw std::logic_error("datatype group has expired"); }
      group.push_back(std::move(locked));
    }

    struct Handles {
      ::z3::context &context;
      std::vector<Z3_constructor> constructors;
      std::vector<Z3_constructor_list> lists;
      ~Handles() {
        for(auto list: lists) { Z3_del_constructor_list(context, list); }
        for(auto constructor: constructors) { Z3_del_constructor(context, constructor); }
      }
    } handles{_z3_context};

    auto serial = _datatype_counter++;
    std::vector<Z3_symbol> sort_names;
    std::vector<Z3_sort> native_sorts(group.size());
    std::vector<::z3::sort> external_sorts;
    sort_names.reserve(group.size());
    handles.lists.reserve(group.size());
    for(std::size_t i = 0; i < group.size(); ++i) {
      auto name = "termface.Datatype!" + std::to_string(serial) + "!" + group[i]->name();
      sort_names.push_back(Z3_mk_string_symbol(_z3_context, name.c_str()));
      std::vector<Z3_constructor> members;
      for(std::size_t j = 0; j < group[i]->constructors().size(); ++j) {
        const auto &constructor = group[i]->constructors()[j];
        auto prefix = "termface.Datatype!" + std::to_string(serial) + "!" + std::to_string(i) + "!";
        auto name_symbol = Z3_mk_string_symbol(_z3_context, (prefix + constructor.name).c_str());
        auto test_symbol = Z3_mk_string_symbol(_z3_context, (prefix + "is!" + constructor.name).c_str());
        std::vector<Z3_symbol> field_names;
        std::vector<Z3_sort> field_sorts;
        std::vector<unsigned> sort_refs;
        for(const auto &field: constructor.fields) {
          field_names.push_back(Z3_mk_string_symbol(_z3_context, (prefix + field.name).c_str()));
          auto recursive = std::dynamic_pointer_cast<core::DatatypeSort>(field.sort);
          auto found = std::find(group.begin(), group.end(), recursive);
          if(recursive && found != group.end()) {
            field_sorts.push_back(nullptr);
            sort_refs.push_back(static_cast<unsigned>(found - group.begin()));
          } else {
            external_sorts.push_back(encode(field.sort));
            field_sorts.push_back(external_sorts.back());
            sort_refs.push_back(0);
          }
        }
        auto native =
                Z3_mk_constructor(_z3_context, name_symbol, test_symbol, static_cast<unsigned>(field_names.size()),
                                  field_names.data(), field_sorts.data(), sort_refs.data());
        _z3_context.check_error();
        handles.constructors.push_back(native);
        members.push_back(native);
      }
      auto list = Z3_mk_constructor_list(_z3_context, static_cast<unsigned>(members.size()), members.data());
      _z3_context.check_error();
      handles.lists.push_back(list);
    }
    Z3_mk_datatypes(_z3_context, static_cast<unsigned>(group.size()), sort_names.data(), native_sorts.data(),
                    handles.lists.data());
    _z3_context.check_error();

    for(std::size_t i = 0; i < group.size(); ++i) {
      ::z3::sort native(_z3_context, native_sorts[i]);
      EncodedDatatype encoded{group[i], native, {}, {}, {}};
      for(std::size_t j = 0; j < group[i]->constructors().size(); ++j) {
        ::z3::func_decl constructor(_z3_context, Z3_get_datatype_sort_constructor(_z3_context, native, j));
        ::z3::func_decl tester(_z3_context, Z3_get_datatype_sort_recognizer(_z3_context, native, j));
        _datatype_operations.emplace(constructor.id(),
                                     DatatypeOperation{DatatypeOperation::Kind::constructor, group[i], j, 0});
        _datatype_operations.emplace(tester.id(), DatatypeOperation{DatatypeOperation::Kind::tester, group[i], j, 0});
        encoded.constructors.push_back(constructor);
        encoded.testers.push_back(tester);
        std::vector<::z3::func_decl> selectors;
        for(std::size_t k = 0; k < group[i]->constructors()[j].fields.size(); ++k) {
          ::z3::func_decl selector(_z3_context, Z3_get_datatype_sort_constructor_accessor(_z3_context, native, j, k));
          _datatype_operations.emplace(selector.id(),
                                       DatatypeOperation{DatatypeOperation::Kind::selector, group[i], j, k});
          selectors.push_back(selector);
        }
        encoded.selectors.push_back(std::move(selectors));
      }
      _datatype_sort_ids.emplace(native.id(), group[i]);
      _datatype_cache.emplace(group[i].get(), std::move(encoded));
    }
    return _datatype_cache.at(sort.get());
  }

  const ExprEncoder::EncodedSizedArray &
  ExprEncoder::_encode_sized_array(const std::shared_ptr<core::SizedArraySort> &sort) {
    auto cached = _sized_array_cache.find(sort.get());
    if(cached != _sized_array_cache.end()) { return cached->second; }
    for(const auto &[_, array]: _sized_array_cache) {
      if(array.original->equals(sort)) { return array; }
    }

    auto id = _sized_array_counter++;
    auto name = "termface.SizedArray!" + std::to_string(id);
    auto data_name = "termface.SizedArray.data!" + std::to_string(id);
    auto size_name = "termface.SizedArray.size!" + std::to_string(id);
    const char *field_names[] = {data_name.c_str(), size_name.c_str()};
    ::z3::sort field_sorts[] = {_z3_context.array_sort(_z3_context.int_sort(), encode(sort->element())),
                                _z3_context.int_sort()};
    ::z3::func_decl_vector projections(_z3_context);
    auto constructor = _z3_context.tuple_sort(name.c_str(), 2, field_names, field_sorts, projections);
    if(projections.size() != 2) { throw std::logic_error("Z3 created an invalid sized array tuple sort"); }
    auto default_element = ::z3::expr(
            _z3_context, Z3_mk_fresh_const(_z3_context, "termface.sized_array.default", field_sorts[0].array_range()));

    auto [entry, _] = _sized_array_cache.emplace(sort.get(), EncodedSizedArray{sort, constructor.range(), constructor,
                                                                               projections[0], projections[1],
                                                                               std::move(default_element)});
    return entry->second;
  }

  ::z3::expr ExprEncoder::_equal(const ::z3::expr &left, const ::z3::expr &right, const core::Sort &sort) {
    if(auto array = std::dynamic_pointer_cast<core::SizedArraySort>(sort)) {
      const auto &encoded = _encode_sized_array(array);
      auto left_size = encoded.size(left);
      auto right_size = encoded.size(right);
      auto index = ::z3::expr(_z3_context,
                              Z3_mk_fresh_const(_z3_context, "termface.sized_array.index", _z3_context.int_sort()));
      auto in_bounds = index >= 0 && index < left_size;
      auto elements_equal = _equal(::z3::select(encoded.data(left), index), ::z3::select(encoded.data(right), index),
                                   array->element());
      return left_size == right_size && ::z3::forall(index, ::z3::implies(in_bounds, elements_equal));
    }

    if(auto array = std::dynamic_pointer_cast<core::ArraySort>(sort); array && _requires_custom_equality(sort)) {
      auto index =
              ::z3::expr(_z3_context, Z3_mk_fresh_const(_z3_context, "termface.array.index", encode(array->index())));
      auto elements_equal = _equal(::z3::select(left, index), ::z3::select(right, index), array->element());
      if(_requires_well_formed(array->index())) {
        elements_equal = ::z3::implies(_well_formed(index, array->index()), elements_equal);
      }
      return ::z3::forall(index, elements_equal);
    }

    return left == right;
  }

  ::z3::expr ExprEncoder::_normalize(const ::z3::expr &value, const core::Sort &sort) {
    if(auto array = std::dynamic_pointer_cast<core::SizedArraySort>(sort)) {
      const auto &encoded = _encode_sized_array(array);
      auto raw_size = encoded.size(value);
      auto size = ::z3::ite(raw_size >= 0, raw_size, _z3_context.int_val(0));
      auto index = ::z3::expr(_z3_context,
                              Z3_mk_fresh_const(_z3_context, "termface.sized_array.normalize", _z3_context.int_sort()));
      auto element = _normalize(::z3::select(encoded.data(value), index), array->element());
      auto fallback = _normalize(encoded.default_element, array->element());
      auto data = ::z3::lambda(index, ::z3::ite(index >= 0 && index < size, element, fallback));
      return encoded.constructor(data, size);
    }

    if(auto array = std::dynamic_pointer_cast<core::ArraySort>(sort); array && _requires_custom_equality(sort)) {
      auto index = ::z3::expr(_z3_context,
                              Z3_mk_fresh_const(_z3_context, "termface.array.normalize", encode(array->index())));
      auto normalized_index = _normalize(index, array->index());
      auto element = _normalize(::z3::select(value, normalized_index), array->element());
      return ::z3::lambda(index, element);
    }

    return value;
  }

  ::z3::expr ExprEncoder::_well_formed(const ::z3::expr &value, const core::Sort &sort) {
    if(auto array = std::dynamic_pointer_cast<core::SizedArraySort>(sort)) {
      const auto &encoded = _encode_sized_array(array);
      auto size = encoded.size(value);
      auto result = size >= 0;
      if(_requires_well_formed(array->element())) {
        auto index = ::z3::expr(_z3_context,
                                Z3_mk_fresh_const(_z3_context, "termface.sized_array.element", _z3_context.int_sort()));
        auto in_bounds = index >= 0 && index < size;
        auto element = ::z3::select(encoded.data(value), index);
        result = result && ::z3::forall(index, ::z3::implies(in_bounds, _well_formed(element, array->element())));
      }
      return result;
    }

    if(auto array = std::dynamic_pointer_cast<core::ArraySort>(sort);
       array && _requires_well_formed(array->element())) {
      auto index =
              ::z3::expr(_z3_context, Z3_mk_fresh_const(_z3_context, "termface.array.element", encode(array->index())));
      auto element_is_valid = _well_formed(::z3::select(value, index), array->element());
      if(_requires_well_formed(array->index())) {
        element_is_valid = ::z3::implies(_well_formed(index, array->index()), element_is_valid);
      }
      return ::z3::forall(index, element_is_valid);
    }

    return _z3_context.bool_val(true);
  }

  bool ExprEncoder::_requires_well_formed(const core::Sort &sort) const {
    if(std::dynamic_pointer_cast<core::SizedArraySort>(sort)) { return true; }
    auto array = std::dynamic_pointer_cast<core::ArraySort>(sort);
    return array && _requires_well_formed(array->element());
  }

  bool ExprEncoder::_requires_custom_equality(const core::Sort &sort) const {
    if(std::dynamic_pointer_cast<core::SizedArraySort>(sort)) { return true; }
    auto array = std::dynamic_pointer_cast<core::ArraySort>(sort);
    return array && (_requires_custom_equality(array->index()) || _requires_custom_equality(array->element()));
  }

  void ExprEncoder::_record_well_formed(const ::z3::expr &value, const core::Sort &sort, bool free_constant) {
    if(_constraint_scopes.empty() || !_requires_well_formed(sort)) { return; }
    auto constraint = _well_formed(value, sort);
    // A free array's nonnegative size is required even if its only occurrence
    // is inside a negated quantifier. Keep bound-dependent terms local.
    if(free_constant && _constraint_scopes.size() > 1) {
      auto &root = _constraint_scopes.front();
      if(root.ids.insert(constraint.id()).second) { root.constraints.push_back(constraint); }
    }
    // Keep the guard next to the read as well. This lets Z3 discharge
    // local index guards while simplifying nested quantifiers.
    auto &scope = _constraint_scopes.back();
    if(scope.ids.insert(constraint.id()).second) { scope.constraints.push_back(std::move(constraint)); }
  }

  ::z3::expr ExprEncoder::_with_constraints(const ::z3::expr &body, const std::vector<::z3::expr> &constraints) {
    if(constraints.empty()) { return body; }
    ::z3::expr_vector conjuncts(_z3_context);
    for(const auto &constraint: constraints) { conjuncts.push_back(constraint); }
    conjuncts.push_back(body);
    return ::z3::mk_and(conjuncts);
  }

  ::z3::expr ExprEncoder::_apply_operator(const core::Operator &op, const std::vector<::z3::expr> &arguments) {
    if(auto operation = _context.datatype_operation(&op)) {
      const auto &datatype = _encode_datatype(operation->sort);
      ::z3::func_decl declaration = operation->kind == core::Context::DatatypeOperation::Kind::constructor
                                            ? datatype.constructors.at(operation->constructor)
                                    : operation->kind == core::Context::DatatypeOperation::Kind::tester
                                            ? datatype.testers.at(operation->constructor)
                                            : datatype.selectors.at(operation->constructor).at(operation->field);
      return declaration(_to_expr_vector(_z3_context, arguments));
    }
    if(auto operation = _context.BitVec.operation(&op)) {
      const auto &name = operation->name;
      const auto &indices = operation->indices;
      auto unary = [&](auto make) -> ::z3::expr {
        _require_arity(op, arguments, 1);
        return ::z3::expr(_z3_context, make(_z3_context, arguments.at(0)));
      };
      auto binary = [&](auto make) -> ::z3::expr {
        _require_arity(op, arguments, 2);
        return ::z3::expr(_z3_context, make(_z3_context, arguments.at(0), arguments.at(1)));
      };
      auto fold = [&](auto make) -> ::z3::expr {
        auto result = arguments.at(0);
        for(std::size_t i = 1; i < arguments.size(); ++i) {
          result = ::z3::expr(_z3_context, make(_z3_context, result, arguments.at(i)));
        }
        return result;
      };
      if(name == "bvnot") { return unary(Z3_mk_bvnot); }
      if(name == "bvredor") { return unary(Z3_mk_bvredor); }
      if(name == "bvredand") { return unary(Z3_mk_bvredand); }
      if(name == "bvneg") { return unary(Z3_mk_bvneg); }
      if(name == "bvand") { return fold(Z3_mk_bvand); }
      if(name == "bvor") { return fold(Z3_mk_bvor); }
      if(name == "bvxor") { return fold(Z3_mk_bvxor); }
      if(name == "bvadd") { return fold(Z3_mk_bvadd); }
      if(name == "bvmul") { return fold(Z3_mk_bvmul); }
      if(name == "bvnand") { return binary(Z3_mk_bvnand); }
      if(name == "bvnor") { return binary(Z3_mk_bvnor); }
      if(name == "bvxnor") { return binary(Z3_mk_bvxnor); }
      if(name == "bvsub") { return binary(Z3_mk_bvsub); }
      if(name == "bvudiv") { return binary(Z3_mk_bvudiv); }
      if(name == "bvurem") { return binary(Z3_mk_bvurem); }
      if(name == "bvsdiv") { return binary(Z3_mk_bvsdiv); }
      if(name == "bvsrem") { return binary(Z3_mk_bvsrem); }
      if(name == "bvsmod") { return binary(Z3_mk_bvsmod); }
      if(name == "bvshl") { return binary(Z3_mk_bvshl); }
      if(name == "bvlshr") { return binary(Z3_mk_bvlshr); }
      if(name == "bvashr") { return binary(Z3_mk_bvashr); }
      if(name == "bvult") { return binary(Z3_mk_bvult); }
      if(name == "bvule") { return binary(Z3_mk_bvule); }
      if(name == "bvugt") { return binary(Z3_mk_bvugt); }
      if(name == "bvuge") { return binary(Z3_mk_bvuge); }
      if(name == "bvslt") { return binary(Z3_mk_bvslt); }
      if(name == "bvsle") { return binary(Z3_mk_bvsle); }
      if(name == "bvsgt") { return binary(Z3_mk_bvsgt); }
      if(name == "bvsge") { return binary(Z3_mk_bvsge); }
      if(name == "concat") { return binary(Z3_mk_concat); }
      if(name == "bvcomp") {
        _require_arity(op, arguments, 2);
        return ::z3::ite(arguments.at(0) == arguments.at(1), _z3_context.bv_val(1, 1), _z3_context.bv_val(0, 1));
      }
      if(name == "extract") {
        _require_arity(op, arguments, 1);
        return arguments.at(0).extract(indices.at(0), indices.at(1));
      }
      if(name == "repeat") { return arguments.at(0).repeat(indices.at(0)); }
      if(name == "zero_extend") { return ::z3::zext(arguments.at(0), indices.at(0)); }
      if(name == "sign_extend") { return ::z3::sext(arguments.at(0), indices.at(0)); }
      if(name == "rotate_left") { return arguments.at(0).rotate_left(indices.at(0)); }
      if(name == "rotate_right") { return arguments.at(0).rotate_right(indices.at(0)); }
      if(name == "int_to_bv") { return ::z3::int2bv(indices.at(0), arguments.at(0)); }
      if(name == "ubv_to_int") { return ::z3::bv2int(arguments.at(0), false); }
      if(name == "sbv_to_int") { return ::z3::bv2int(arguments.at(0), true); }
      if(name == "bvnego") { return !::z3::bvneg_no_overflow(arguments.at(0)); }
      if(name == "bvuaddo") { return !::z3::bvadd_no_overflow(arguments.at(0), arguments.at(1), false); }
      if(name == "bvsaddo") {
        return !::z3::bvadd_no_overflow(arguments.at(0), arguments.at(1), true) ||
               !::z3::bvadd_no_underflow(arguments.at(0), arguments.at(1));
      }
      if(name == "bvumulo") { return !::z3::bvmul_no_overflow(arguments.at(0), arguments.at(1), false); }
      if(name == "bvsmulo") {
        return !::z3::bvmul_no_overflow(arguments.at(0), arguments.at(1), true) ||
               !::z3::bvmul_no_underflow(arguments.at(0), arguments.at(1));
      }
      if(name == "bvusubo") { return ::z3::ult(arguments.at(0), arguments.at(1)); }
      if(name == "bvssubo") {
        return !::z3::bvsub_no_overflow(arguments.at(0), arguments.at(1)) ||
               !::z3::bvsub_no_underflow(arguments.at(0), arguments.at(1), true);
      }
      if(name == "bvsdivo") { return !::z3::bvsdiv_no_overflow(arguments.at(0), arguments.at(1)); }
    }
    // Array
    if(&op == _context.Array.operators.select.get()) {
      _require_arity(op, arguments, 2);
      // Expose read-over-write before quantifier instantiation. Leaving stores
      // under quantified selects can prevent model construction even for simple
      // array-property obligations. The last matching write takes precedence.
      auto array = arguments.at(0);
      std::vector<::z3::expr> stores;
      while(array.is_app() && array.decl().decl_kind() == Z3_OP_STORE) {
        stores.push_back(array);
        array = array.arg(0);
      }
      auto result = ::z3::select(array, arguments.at(1));
      for(auto store = stores.rbegin(); store != stores.rend(); ++store) {
        result = ::z3::ite(store->arg(1) == arguments.at(1), store->arg(2), result);
      }
      return result;
    }
    if(&op == _context.Array.operators.store.get()) {
      _require_arity(op, arguments, 3);
      return ::z3::store(arguments.at(0), arguments.at(1), arguments.at(2));
    }

    // SizedArray
    if(&op == _context.SizedArray.operators.select.get()) {
      _require_arity(op, arguments, 3);
      auto operand_sort = arguments.at(0).get_sort();
      auto original_sort = sized_array_sort(operand_sort);
      if(!original_sort) { throw std::logic_error("SizedArray.select operand has an unknown sort"); }
      const auto &encoded = _encode_sized_array(original_sort);
      auto index = arguments.at(1);
      auto in_bounds = index >= 0 && index < encoded.size(arguments.at(0));
      return ::z3::ite(in_bounds, ::z3::select(encoded.data(arguments.at(0)), index), arguments.at(2));
    }
    if(&op == _context.SizedArray.operators.store.get()) {
      _require_arity(op, arguments, 3);
      auto original_sort = sized_array_sort(arguments.at(0).get_sort());
      if(!original_sort) { throw std::logic_error("SizedArray.store operand has an unknown sort"); }
      const auto &encoded = _encode_sized_array(original_sort);
      auto size = encoded.size(arguments.at(0));
      auto index = arguments.at(1);
      auto in_bounds = index >= 0 && index < size;
      auto data = ::z3::ite(in_bounds, ::z3::store(encoded.data(arguments.at(0)), index, arguments.at(2)),
                            encoded.data(arguments.at(0)));
      return encoded.constructor(data, size);
    }
    if(&op == _context.SizedArray.operators.size.get()) {
      _require_arity(op, arguments, 1);
      auto original_sort = sized_array_sort(arguments.front().get_sort());
      if(!original_sort) { throw std::logic_error("SizedArray.size operand has an unknown sort"); }
      return _encode_sized_array(original_sort).size(arguments.front());
    }

    // Core
    if(&op == _context.Bool.operators.Not.get()) {
      _require_arity(op, arguments, 1);
      return !arguments.front();
    }
    if(&op == _context.Bool.operators.And.get()) { return ::z3::mk_and(_to_expr_vector(_z3_context, arguments)); }
    if(&op == _context.Bool.operators.Or.get()) { return ::z3::mk_or(_to_expr_vector(_z3_context, arguments)); }
    if(&op == _context.Bool.operators.Xor.get()) {
      if(arguments.empty()) { throw std::logic_error("xor expects at least one argument"); }
      auto result = arguments.front();
      for(std::size_t i = 1; i < arguments.size(); i++) { result = result ^ arguments.at(i); }
      return result;
    }
    if(&op == _context.Bool.operators.implies.get()) {
      _require_arity(op, arguments, 2);
      return ::z3::implies(arguments.at(0), arguments.at(1));
    }
    if(&op == _context.Bool.operators.ite.get()) {
      _require_arity(op, arguments, 3);
      return ::z3::ite(arguments.at(0), arguments.at(1), arguments.at(2));
    }
    if(&op == _context.Bool.operators.eq.get()) {
      if(arguments.empty()) { throw std::logic_error("= expects at least one argument"); }
      if(arguments.size() == 1) { return _z3_context.bool_val(true); }

      std::vector<::z3::expr> equalities;
      equalities.reserve(arguments.size() - 1);
      for(std::size_t i = 1; i < arguments.size(); i++) {
        equalities.push_back(arguments.at(i - 1) == arguments.at(i));
      }
      return ::z3::mk_and(_to_expr_vector(_z3_context, equalities));
    }
    if(&op == _context.Bool.operators.distinct.get()) {
      if(arguments.empty()) { throw std::logic_error("distinct expects at least one argument"); }
      if(arguments.size() == 1) { return _z3_context.bool_val(true); }
      return ::z3::distinct(_to_expr_vector(_z3_context, arguments));
    }

    // Int
    if(&op == _context.Int.operators.add.get()) {
      if(arguments.empty()) { throw std::logic_error("+ expects at least one argument"); }
      auto result = arguments.front();
      for(std::size_t i = 1; i < arguments.size(); i++) { result = result + arguments.at(i); }
      return result;
    }
    if(&op == _context.Int.operators.sub.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) - arguments.at(1);
    }
    if(&op == _context.Int.operators.mul.get()) {
      if(arguments.empty()) { throw std::logic_error("* expects at least one argument"); }
      auto result = arguments.front();
      for(std::size_t i = 1; i < arguments.size(); i++) { result = result * arguments.at(i); }
      return result;
    }
    if(&op == _context.Int.operators.div.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) / arguments.at(1);
    }
    if(&op == _context.Int.operators.mod.get()) {
      _require_arity(op, arguments, 2);
      return ::z3::mod(arguments.at(0), arguments.at(1));
    }
    if(&op == _context.Int.operators.abs.get()) {
      _require_arity(op, arguments, 1);
      return ::z3::abs(arguments.front());
    }
    if(&op == _context.Int.operators.neg.get()) {
      _require_arity(op, arguments, 1);
      return -arguments.front();
    }
    if(&op == _context.Int.operators.lt.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) < arguments.at(1);
    }
    if(&op == _context.Int.operators.le.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) <= arguments.at(1);
    }
    if(&op == _context.Int.operators.gt.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) > arguments.at(1);
    }
    if(&op == _context.Int.operators.ge.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) >= arguments.at(1);
    }

    // Real and mixed Int/Real conversions
    if(&op == _context.Real.operators.add.get() || &op == _context.Real.operators.mul.get()) {
      if(arguments.empty()) { throw std::logic_error(op.name() + " expects at least one argument"); }
      auto result = arguments.front();
      for(std::size_t i = 1; i < arguments.size(); ++i) {
        result = &op == _context.Real.operators.add.get() ? result + arguments.at(i) : result * arguments.at(i);
      }
      return result;
    }
    if(&op == _context.Real.operators.sub.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) - arguments.at(1);
    }
    if(&op == _context.Real.operators.div.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) / arguments.at(1);
    }
    if(&op == _context.Real.operators.neg.get()) {
      _require_arity(op, arguments, 1);
      return -arguments.front();
    }
    if(&op == _context.Real.operators.lt.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) < arguments.at(1);
    }
    if(&op == _context.Real.operators.le.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) <= arguments.at(1);
    }
    if(&op == _context.Real.operators.gt.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) > arguments.at(1);
    }
    if(&op == _context.Real.operators.ge.get()) {
      _require_arity(op, arguments, 2);
      return arguments.at(0) >= arguments.at(1);
    }
    if(&op == _context.Real.operators.to_real.get()) {
      _require_arity(op, arguments, 1);
      return ::z3::to_real(arguments.front());
    }
    if(&op == _context.Real.operators.to_int.get()) {
      _require_arity(op, arguments, 1);
      return ::z3::expr(_z3_context, Z3_mk_real2int(_z3_context, arguments.front()));
    }
    if(&op == _context.Real.operators.is_int.get()) {
      _require_arity(op, arguments, 1);
      return ::z3::is_int(arguments.front());
    }

    throw std::logic_error("unsupported operator for Z3 encoding: " + op.name());
  }

  const ::z3::expr *ExprEncoder::_lookup_bound(const core::Constant &constant) const {
    for(auto scope = _bound_scopes.rbegin(); scope != _bound_scopes.rend(); ++scope) {
      auto found = scope->find(&constant);
      if(found != scope->end()) { return &found->second; }
    }
    return nullptr;
  }

  ExprEncoder::BoundScopeGuard::BoundScopeGuard(ExprEncoder &encoder) : _encoder(encoder) {
    _encoder._bound_scopes.emplace_back();
  }

  ExprEncoder::BoundScopeGuard::~BoundScopeGuard() { _encoder._bound_scopes.pop_back(); }

} // namespace termface::solvers::z3
