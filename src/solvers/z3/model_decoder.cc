// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "model_decoder.hh"

#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <z3.h>
#include "termface/core/context.hh"

#include "expr_encoder.hh"
#include "bit_vector_decoder.hh"

namespace termface::solvers::z3 {

  namespace {

    void require_arity(const ::z3::expr &term, unsigned arity) {
      if(term.num_args() != arity) {
        throw core::ModelEvaluationError("unexpected Z3 model term arity: " + term.to_string());
      }
    }

    bool has_free_variable(const ::z3::expr &term, unsigned local_binders = 0) {
      if(term.is_var()) { return Z3_get_index_value(term.ctx(), term) >= local_binders; }
      if(term.is_lambda()) {
        auto binders = Z3_get_quantifier_num_bound(term.ctx(), term);
        return has_free_variable(term.body(), local_binders + binders);
      }
      if(!term.is_app()) { return false; }
      for(unsigned i = 0; i < term.num_args(); ++i) {
        if(has_free_variable(term.arg(i), local_binders)) { return true; }
      }
      return false;
    }

    constexpr std::uint64_t sized_array_materialization_limit = 1'000'000;

  } // namespace

  //*-- ModelDecoder
  ModelDecoder::ModelDecoder(core::Context &context, const ::z3::model &model, ExprEncoder &encoder)
      : _context(context), _model(model), _encoder(encoder), _state(std::make_shared<core::ModelState>(context)) {}

  core::Value ModelDecoder::decode(const ::z3::expr &value, const core::Sort &sort) {
    if(auto array = std::dynamic_pointer_cast<core::ArraySort>(sort)) { return _decode_array(value, array, {}); }

    if(auto array = std::dynamic_pointer_cast<core::SizedArraySort>(sort)) {
      auto size_term = _model.eval(_encoder.sized_array_size(value, array), true);
      std::uint64_t size = 0;
      if(!Z3_get_numeral_uint64(size_term.ctx(), size_term, &size)) {
        throw core::ModelEvaluationError("Z3 returned a nonnegative sized array size that cannot be represented");
      }
      if(size > sized_array_materialization_limit || size > std::numeric_limits<std::size_t>::max()) {
        throw core::ModelEvaluationError("sized array model value is too large to materialize");
      }

      auto data = _encoder.sized_array_data(value, array);
      std::vector<core::Value> elements;
      elements.reserve(static_cast<std::size_t>(size));
      for(std::uint64_t i = 0; i < size; ++i) {
        auto element = _model.eval(::z3::select(data, value.ctx().int_val(i)), true);
        elements.push_back(decode(element, array->element()));
      }
      return std::make_shared<core::SizedArrayValue>(array, std::move(elements), _context);
    }

    if(auto enumeration = std::dynamic_pointer_cast<core::EnumSort>(sort)) {
      return std::make_shared<core::EnumValue>(enumeration, _encoder.enum_member_index(value, enumeration), _context);
    }

    if(auto datatype = std::dynamic_pointer_cast<core::DatatypeSort>(sort)) {
      auto operation = value.is_app() ? _encoder.datatype_operation(value.decl()) : nullptr;
      if(!operation || operation->kind != ExprEncoder::DatatypeOperation::Kind::constructor ||
         operation->sort != datatype) {
        throw core::ModelEvaluationError("Z3 returned a non-constructor datatype value: " + value.to_string());
      }
      std::vector<core::Value> fields;
      const auto &signature = datatype->constructors()[operation->constructor].fields;
      if(value.num_args() != signature.size()) {
        throw core::ModelEvaluationError("Z3 datatype constructor arity does not match");
      }
      for(unsigned i = 0; i < value.num_args(); ++i) { fields.push_back(decode(value.arg(i), signature[i].sort)); }
      return std::make_shared<core::DatatypeValue>(datatype, operation->constructor, std::move(fields), _context);
    }

    if(std::dynamic_pointer_cast<core::BoolSort>(sort)) {
      if(value.is_true()) { return _context.Bool.value(true); }
      if(value.is_false()) { return _context.Bool.value(false); }
      throw core::ModelEvaluationError("Z3 returned a non-Boolean value");
    }

    if(std::dynamic_pointer_cast<core::IntSort>(sort)) {
      if(!value.is_numeral()) { throw core::ModelEvaluationError("Z3 returned a non-integer value"); }
      const char *numeral = Z3_get_numeral_string(value.ctx(), value);
      if(!numeral) { throw core::ModelEvaluationError("failed to extract Z3 numeral"); }
      return _context.Int.value(numeral);
    }

    if(std::dynamic_pointer_cast<core::RealSort>(sort)) {
      if(!value.is_numeral()) { throw core::ModelEvaluationError("Z3 returned a non-rational real value"); }
      const char *numeral = Z3_get_numeral_string(value.ctx(), value);
      if(!numeral) { throw core::ModelEvaluationError("failed to extract Z3 real numeral"); }
      return _context.Real.value(numeral);
    }

    if(auto bit_vector = std::dynamic_pointer_cast<core::BitVecSort>(sort)) {
      if(!value.is_numeral() || !value.get_sort().is_bv() || value.get_sort().bv_size() != bit_vector->width()) {
        throw core::ModelEvaluationError("Z3 returned a non-bit-vector value");
      }
      const char *bits = Z3_get_numeral_binary_string(value.ctx(), value);
      if(!bits) { throw core::ModelEvaluationError("failed to extract Z3 bit-vector numeral"); }
      std::string binary(bits);
      binary.insert(0, bit_vector->width() - binary.size(), '0');
      return _context.BitVec.binary(std::move(binary));
    }

    throw core::ModelEvaluationError("unsupported sort for model evaluation");
  }

  core::Value ModelDecoder::function(const ::z3::func_decl &declaration) {
    _decode_functions();

    auto found = _function_ids.find(declaration.id());
    if(found == _function_ids.end()) {
      throw core::ModelEvaluationError("function interpretation is missing from the decoded model");
    }
    return _state->function(found->second);
  }

  void ModelDecoder::_decode_functions() {
    if(_functions_decoded || _functions_decoding) { return; }

    _functions_decoding = true;
    for(unsigned i = 0; i < _model.num_funcs(); ++i) { _reserve(_model.get_func_decl(i)); }
    for(std::size_t i = 0; i < _declarations.size(); ++i) { _decode_function(_declarations.at(i)); }
    _functions_decoding = false;
    _functions_decoded = true;
  }

  core::Sort ModelDecoder::_decode_sort(const ::z3::sort &sort) const {
    if(sort.is_bool()) { return _context.Bool.sort(); }
    if(sort.is_int()) { return _context.Int.sort(); }
    if(sort.is_real()) { return _context.Real.sort(); }
    if(sort.is_bv()) { return _context.BitVec.sort(sort.bv_size()); }
    if(auto datatype = _encoder.datatype_sort(sort)) { return datatype; }
    if(sort.is_array()) {
      return _context.Array.sort(_decode_sort(sort.array_domain()), _decode_sort(sort.array_range()));
    }
    if(auto enumeration = _encoder.enum_sort(sort)) { return enumeration; }
    if(auto array = _encoder.sized_array_sort(sort)) { return array; }
    throw core::ModelEvaluationError("unsupported Z3 model sort: " + sort.to_string());
  }

  std::shared_ptr<core::UFSort> ModelDecoder::_decode_function_sort(const ::z3::func_decl &declaration) const {
    std::vector<core::Sort> domain;
    domain.reserve(declaration.arity());
    for(unsigned i = 0; i < declaration.arity(); ++i) { domain.push_back(_decode_sort(declaration.domain(i))); }

    return std::dynamic_pointer_cast<core::UFSort>(
            _context.UF.sort(std::move(domain), _decode_sort(declaration.range())));
  }

  core::InterpretationId ModelDecoder::_reserve(const ::z3::func_decl &declaration) {
    auto found = _function_ids.find(declaration.id());
    if(found != _function_ids.end()) { return found->second; }
    if(declaration.arity() == 0) {
      throw core::ModelEvaluationError("a scalar Z3 declaration cannot be used as a function");
    }
    if(!_model.has_interp(declaration)) {
      throw core::ModelEvaluationError("Z3 function has no model interpretation: " + declaration.name().str());
    }

    auto sort = _decode_function_sort(declaration);
    auto symbol = _context.constant("$model.fn!" + std::to_string(declaration.id()), sort);
    auto id = _state->reserve_function(std::move(symbol), std::move(sort));
    _function_ids.emplace(declaration.id(), id);
    _declarations.push_back(declaration);
    return id;
  }

  core::Expr ModelDecoder::_decode_term(const ::z3::expr &term, const core::Sort &expected,
                                        const std::vector<core::Expr> &bound) {
    if(term.is_var()) {
      auto index = Z3_get_index_value(term.ctx(), term);
      if(index >= bound.size()) { throw core::ModelEvaluationError("unbound Z3 model variable"); }
      auto result = bound.at(index);
      if(!result->sort()->equals(expected)) {
        throw core::ModelEvaluationError("Z3 bound variable sort does not match the expected sort");
      }
      return result;
    }

    if(auto array = std::dynamic_pointer_cast<core::ArraySort>(expected)) {
      return _decode_array(term, array, bound)->expr();
    }
    if(std::dynamic_pointer_cast<core::SizedArraySort>(expected)) { return decode(term, expected)->expr(); }
    if(std::dynamic_pointer_cast<core::EnumSort>(expected)) { return decode(term, expected)->expr(); }

    if(term.is_true()) { return _context.Bool.True(); }
    if(term.is_false()) { return _context.Bool.False(); }
    if(term.is_numeral()) { return decode(term, expected)->expr(); }
    if(!term.is_app()) { throw core::ModelEvaluationError("unsupported Z3 model term: " + term.to_string()); }

    auto kind = term.decl().decl_kind();
    if(auto operation = _encoder.datatype_operation(term.decl())) {
      core::DatatypeType datatype(operation->sort, _context);
      std::vector<core::Expr> arguments;
      arguments.reserve(term.num_args());
      for(unsigned i = 0; i < term.num_args(); ++i) {
        arguments.push_back(_decode_term(term.arg(i), _decode_sort(term.arg(i).get_sort()), bound));
      }
      if(operation->kind == ExprEncoder::DatatypeOperation::Kind::constructor) {
        return datatype.make(operation->sort->constructors()[operation->constructor].name, std::move(arguments));
      }
      if(operation->kind == ExprEncoder::DatatypeOperation::Kind::tester) {
        return datatype.is(operation->sort->constructors()[operation->constructor].name, arguments.at(0));
      }
      return datatype.select(operation->sort->constructors()[operation->constructor].fields[operation->field].name,
                             arguments.at(0));
    }
    if(auto operation = bit_vector_operation(term)) {
      std::vector<core::Expr> arguments;
      arguments.reserve(term.num_args());
      for(unsigned i = 0; i < term.num_args(); ++i) {
        arguments.push_back(_decode_term(term.arg(i), _decode_sort(term.arg(i).get_sort()), bound));
      }
      return _context.BitVec.apply(operation->first, std::move(operation->second), std::move(arguments));
    }
    if(kind == Z3_OP_UNINTERPRETED) { return _decode_uninterpreted(term, expected, bound); }
    if(kind == Z3_OP_ITE) {
      require_arity(term, 3);
      return _context.ite(_decode_term(term.arg(0), _context.Bool.sort(), bound),
                          _decode_term(term.arg(1), expected, bound), _decode_term(term.arg(2), expected, bound));
    }
    if(kind == Z3_OP_SELECT) {
      require_arity(term, 2);
      auto array_sort = std::dynamic_pointer_cast<core::ArraySort>(_decode_sort(term.arg(0).get_sort()));
      if(!array_sort) { throw core::ModelEvaluationError("Z3 select operand is not an array"); }
      return _context.select(_decode_term(term.arg(0), array_sort, bound),
                             _decode_term(term.arg(1), array_sort->index(), bound));
    }

    if(kind == Z3_OP_NOT) {
      require_arity(term, 1);
      return _context.Not(_decode_term(term.arg(0), _context.Bool.sort(), bound));
    }
    if(kind == Z3_OP_AND || kind == Z3_OP_OR || kind == Z3_OP_XOR) {
      std::vector<core::Expr> arguments;
      arguments.reserve(term.num_args());
      for(unsigned i = 0; i < term.num_args(); ++i) {
        arguments.push_back(_decode_term(term.arg(i), _context.Bool.sort(), bound));
      }
      if(arguments.empty()) { return kind == Z3_OP_AND ? _context.Bool.True() : _context.Bool.False(); }
      if(arguments.size() == 1) { return arguments.front(); }
      const auto &op = kind == Z3_OP_AND  ? _context.Bool.operators.And
                       : kind == Z3_OP_OR ? _context.Bool.operators.Or
                                          : _context.Bool.operators.Xor;
      return _context.apply(*op, std::move(arguments));
    }
    if(kind == Z3_OP_IMPLIES) {
      require_arity(term, 2);
      return _context.implies(_decode_term(term.arg(0), _context.Bool.sort(), bound),
                              _decode_term(term.arg(1), _context.Bool.sort(), bound));
    }
    if(kind == Z3_OP_EQ || kind == Z3_OP_IFF || kind == Z3_OP_DISTINCT) {
      if(term.num_args() < 2) { return _context.Bool.True(); }
      std::vector<core::Expr> arguments;
      arguments.reserve(term.num_args());
      auto operand_sort = _decode_sort(term.arg(0).get_sort());
      for(unsigned i = 0; i < term.num_args(); ++i) {
        arguments.push_back(_decode_term(term.arg(i), operand_sort, bound));
      }
      return _context.apply(kind == Z3_OP_DISTINCT ? *_context.Bool.operators.distinct : *_context.Bool.operators.eq,
                            std::move(arguments));
    }

    if(kind == Z3_OP_ADD || kind == Z3_OP_MUL) {
      std::vector<core::Expr> arguments;
      arguments.reserve(term.num_args());
      for(unsigned i = 0; i < term.num_args(); ++i) { arguments.push_back(_decode_term(term.arg(i), expected, bound)); }
      if(arguments.empty()) {
        auto value = kind == Z3_OP_ADD ? "0" : "1";
        return expected->is_real() ? _context.Real.value(value)->expr() : _context.Int.value(value)->expr();
      }
      if(arguments.size() == 1) { return arguments.front(); }
      return kind == Z3_OP_ADD ? _context.add(std::move(arguments)) : _context.mul(std::move(arguments));
    }
    if(kind == Z3_OP_SUB) {
      if(term.num_args() == 1) { return _context.neg(_decode_term(term.arg(0), expected, bound)); }
      if(term.num_args() < 2) {
        throw core::ModelEvaluationError("unexpected Z3 subtraction arity: " + term.to_string());
      }
      auto result = _decode_term(term.arg(0), expected, bound);
      for(unsigned i = 1; i < term.num_args(); ++i) {
        result = _context.sub(std::move(result), _decode_term(term.arg(i), expected, bound));
      }
      return result;
    }
    if(kind == Z3_OP_UMINUS) {
      require_arity(term, 1);
      return _context.neg(_decode_term(term.arg(0), expected, bound));
    }
    if(kind == Z3_OP_DIV || kind == Z3_OP_IDIV) {
      require_arity(term, 2);
      return _context.div(_decode_term(term.arg(0), expected, bound), _decode_term(term.arg(1), expected, bound));
    }
    if(kind == Z3_OP_MOD) {
      require_arity(term, 2);
      return _context.mod(_decode_term(term.arg(0), expected, bound), _decode_term(term.arg(1), expected, bound));
    }
    if(kind == Z3_OP_ABS) {
      require_arity(term, 1);
      return _context.abs(_decode_term(term.arg(0), expected, bound));
    }
    if(kind == Z3_OP_TO_REAL) {
      require_arity(term, 1);
      return _context.to_real(_decode_term(term.arg(0), _context.Int.sort(), bound));
    }
    if(kind == Z3_OP_TO_INT) {
      require_arity(term, 1);
      return _context.to_int(_decode_term(term.arg(0), _context.Real.sort(), bound));
    }
    if(kind == Z3_OP_IS_INT) {
      require_arity(term, 1);
      return _context.is_int(_decode_term(term.arg(0), _context.Real.sort(), bound));
    }
    if(kind == Z3_OP_LT || kind == Z3_OP_LE || kind == Z3_OP_GT || kind == Z3_OP_GE) {
      require_arity(term, 2);
      auto operand_sort = _decode_sort(term.arg(0).get_sort());
      auto left = _decode_term(term.arg(0), operand_sort, bound);
      auto right = _decode_term(term.arg(1), operand_sort, bound);
      if(kind == Z3_OP_LT) { return _context.lt(std::move(left), std::move(right)); }
      if(kind == Z3_OP_LE) { return _context.le(std::move(left), std::move(right)); }
      if(kind == Z3_OP_GT) { return _context.gt(std::move(left), std::move(right)); }
      return _context.ge(std::move(left), std::move(right));
    }

    throw core::ModelEvaluationError("unsupported Z3 model term: " + term.to_string());
  }

  core::Expr ModelDecoder::_decode_uninterpreted(const ::z3::expr &term, const core::Sort &expected,
                                                 const std::vector<core::Expr> &bound) {
    if(term.num_args() == 0) {
      auto evaluated = _model.eval(term, true);
      return decode(evaluated, expected)->expr();
    }

    auto id = _reserve(term.decl());
    const auto &slot = _state->interpretation(id);
    auto sort = std::dynamic_pointer_cast<core::UFSort>(slot.definition.sort);
    if(!sort) { throw core::ModelEvaluationError("Z3 function refers to a non-function interpretation"); }
    if(term.num_args() != sort->domain().size()) {
      throw core::ModelEvaluationError("Z3 function application arity does not match its declaration");
    }

    std::vector<core::Expr> arguments;
    arguments.reserve(term.num_args());
    for(unsigned i = 0; i < term.num_args(); ++i) {
      arguments.push_back(_decode_term(term.arg(i), sort->domain().at(i), bound));
    }
    return _context.apply(slot.internal_symbol, std::move(arguments));
  }

  void ModelDecoder::_decode_function(const ::z3::func_decl &declaration) {
    auto id = _function_ids.at(declaration.id());
    auto sort = std::dynamic_pointer_cast<core::UFSort>(_state->interpretation(id).definition.sort);
    if(!sort) { throw core::ModelEvaluationError("Z3 function refers to a non-function interpretation"); }
    auto interpretation = _model.get_func_interp(declaration);

    std::vector<core::Expr> function_parameters;
    function_parameters.reserve(sort->domain().size());
    for(const auto &domain: sort->domain()) {
      function_parameters.push_back(_context.fresh_constant("$model.arg", domain));
    }
    // Function interpretations expose their arguments in declaration order,
    // even though quantified expressions use reversed de Bruijn binders.
    auto interpretation_parameters = function_parameters;

    auto array_range = std::dynamic_pointer_cast<core::ArraySort>(sort->range());
    auto definition_parameters = function_parameters;
    std::vector<core::Expr> array_parameters;
    for(auto current = array_range; current; current = std::dynamic_pointer_cast<core::ArraySort>(current->element())) {
      array_parameters.push_back(_context.fresh_constant("$model.index", current->index()));
    }
    definition_parameters.insert(definition_parameters.end(), array_parameters.begin(), array_parameters.end());
    auto decode_result = [&](const ::z3::expr &term) {
      return array_range ? _decode_array_body(term, array_range, array_parameters, 0, interpretation_parameters)
                         : _decode_term(term, sort->range(), interpretation_parameters);
    };

    auto body = decode_result(interpretation.else_value());
    for(unsigned i = interpretation.num_entries(); i > 0; --i) {
      auto entry = interpretation.entry(i - 1);
      if(entry.num_args() != function_parameters.size()) {
        throw core::ModelEvaluationError("Z3 function interpretation arity does not match its declaration");
      }

      std::vector<core::Expr> matches;
      matches.reserve(function_parameters.size());
      for(unsigned j = 0; j < entry.num_args(); ++j) {
        matches.push_back(_context.eq(function_parameters.at(j), _decode_term(entry.arg(j), sort->domain().at(j), {})));
      }
      auto condition =
              matches.size() == 1 ? matches.front() : _context.apply(*_context.Bool.operators.And, std::move(matches));
      body = _context.ite(std::move(condition), decode_result(entry.value()), std::move(body));
    }

    _state->define_function(id, std::move(definition_parameters), std::move(body));
  }

  core::Value ModelDecoder::_decode_array(const ::z3::expr &term, const std::shared_ptr<core::ArraySort> &sort,
                                          const std::vector<core::Expr> &bound) {
    if(!bound.empty() && has_free_variable(term)) {
      throw core::ModelEvaluationError("cannot materialize an array term that captures model parameters");
    }

    _decode_functions();

    auto found = _array_ids.find(term.id());
    if(found != _array_ids.end()) { return _state->array(found->second); }

    auto symbol = _context.fresh_constant("$model.array", sort);
    auto id = _state->reserve_array(std::move(symbol), sort);
    _array_ids.emplace(term.id(), id);

    std::vector<core::Expr> parameters;
    for(auto current = sort; current; current = std::dynamic_pointer_cast<core::ArraySort>(current->element())) {
      parameters.push_back(_context.fresh_constant("$model.index", current->index()));
    }
    auto body = _decode_array_body(term, sort, parameters, 0, {});
    _state->define_array(id, std::move(parameters), std::move(body));
    return _state->array(id);
  }

  core::Expr ModelDecoder::_decode_array_body(const ::z3::expr &term, const std::shared_ptr<core::ArraySort> &sort,
                                              const std::vector<core::Expr> &parameters, std::size_t depth,
                                              const std::vector<core::Expr> &bound) {
    const auto &parameter = parameters.at(depth);
    if(term.is_app()) {
      auto kind = term.decl().decl_kind();
      if(kind == Z3_OP_CONST_ARRAY) {
        require_arity(term, 1);
        return _decode_array_element(term.arg(0), sort->element(), parameters, depth + 1, bound);
      }
      if(kind == Z3_OP_STORE) {
        require_arity(term, 3);
        auto index = _decode_term(term.arg(1), sort->index(), bound);
        auto value = _decode_array_element(term.arg(2), sort->element(), parameters, depth + 1, bound);
        auto base = _decode_array_body(term.arg(0), sort, parameters, depth, bound);
        return _context.ite(_context.eq(parameter, std::move(index)), std::move(value), std::move(base));
      }
      if(kind == Z3_OP_ITE) {
        require_arity(term, 3);
        return _context.ite(_decode_term(term.arg(0), _context.Bool.sort(), bound),
                            _decode_array_body(term.arg(1), sort, parameters, depth, bound),
                            _decode_array_body(term.arg(2), sort, parameters, depth, bound));
      }
      if(kind == Z3_OP_SELECT) {
        require_arity(term, 2);
        auto source_sort = std::dynamic_pointer_cast<core::ArraySort>(_decode_sort(term.arg(0).get_sort()));
        if(!source_sort || !source_sort->element()->equals(sort)) {
          throw core::ModelEvaluationError("Z3 nested select does not match the expected array sort");
        }

        std::vector<core::Expr> indices;
        indices.reserve(parameters.size() - depth + 1);
        indices.push_back(_decode_term(term.arg(1), source_sort->index(), bound));
        indices.insert(indices.end(), parameters.begin() + static_cast<std::ptrdiff_t>(depth), parameters.end());
        return _decode_array_body(term.arg(0), source_sort, indices, 0, bound);
      }
      if(Z3_is_as_array(term.ctx(), term)) {
        auto declaration = ::z3::func_decl(term.ctx(), Z3_get_as_array_func_decl(term.ctx(), term));
        auto function_id = _reserve(declaration);
        const auto &slot = _state->interpretation(function_id);
        auto function_sort = std::dynamic_pointer_cast<core::UFSort>(slot.definition.sort);
        if(!function_sort || function_sort->domain().size() != 1 ||
           !function_sort->domain().front()->equals(sort->index()) ||
           !function_sort->range()->equals(sort->element())) {
          throw core::ModelEvaluationError("Z3 as-array function does not match the expected array sort");
        }
        auto result = _context.apply(slot.internal_symbol, {parameter});
        auto result_sort = std::dynamic_pointer_cast<core::ArraySort>(sort->element());
        auto next_depth = depth + 1;
        while(result_sort) {
          result = _context.select(std::move(result), parameters.at(next_depth++));
          result_sort = std::dynamic_pointer_cast<core::ArraySort>(result_sort->element());
        }
        return result;
      }
      if(kind == Z3_OP_UNINTERPRETED && term.num_args() == 0) {
        auto evaluated = _model.eval(term, true);
        if(Z3_is_eq_ast(term.ctx(), term, evaluated)) {
          throw core::ModelEvaluationError("Z3 array declaration has no model interpretation");
        }
        return _decode_array_body(evaluated, sort, parameters, depth, bound);
      }
      if(kind == Z3_OP_UNINTERPRETED) {
        auto result = _decode_uninterpreted(term, sort, bound);
        auto result_sort = sort;
        auto next_depth = depth;
        while(result_sort) {
          result = _context.select(std::move(result), parameters.at(next_depth++));
          result_sort = std::dynamic_pointer_cast<core::ArraySort>(result_sort->element());
        }
        return result;
      }
    }

    if(term.is_lambda()) {
      if(Z3_get_quantifier_num_bound(term.ctx(), term) != 1) {
        throw core::ModelEvaluationError("Z3 array lambda must bind exactly one index");
      }
      auto lambda_bound = bound;
      lambda_bound.insert(lambda_bound.begin(), parameter);
      return _decode_array_element(term.body(), sort->element(), parameters, depth + 1, lambda_bound);
    }

    throw core::ModelEvaluationError("unsupported Z3 array interpretation: " + term.to_string());
  }

  core::Expr ModelDecoder::_decode_array_element(const ::z3::expr &term, const core::Sort &sort,
                                                 const std::vector<core::Expr> &parameters, std::size_t depth,
                                                 const std::vector<core::Expr> &bound) {
    if(auto array = std::dynamic_pointer_cast<core::ArraySort>(sort)) {
      return _decode_array_body(term, array, parameters, depth, bound);
    }
    return _decode_term(term, sort, bound);
  }

} // namespace termface::solvers::z3
