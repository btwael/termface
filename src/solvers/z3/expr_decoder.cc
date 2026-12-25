// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "expr_decoder.hh"

#include <stdexcept>
#include <string>
#include <z3.h>

#include "expr_encoder.hh"
#include "bit_vector_decoder.hh"
#include "termface/core/context.hh"

namespace termface::solvers::z3 {

  namespace {

    void _require_arity(const ::z3::expr &application, unsigned expected) {
      if(application.num_args() != expected) {
        throw std::logic_error("unexpected Z3 expression arity: " + application.to_string());
      }
    }

  } // namespace

  //*-- ExprDecoder
  core::Expr ExprDecoder::decode(const ::z3::expr &expr) {
    if(auto original = _encoder.original_constant(expr)) { return original; }
    if(expr.is_var()) { throw std::logic_error("cannot decode a free Z3 bound variable"); }
    if(expr.is_quantifier()) {
      throw std::logic_error("cannot decode a quantified Z3 expression: " + expr.to_string());
    }
    if(expr.is_true()) { return _context.Bool.True(); }
    if(expr.is_false()) { return _context.Bool.False(); }

    if(expr.is_numeral()) {
      if(expr.get_sort().is_bv()) {
        const char *bits = Z3_get_numeral_binary_string(expr.ctx(), expr);
        if(!bits) { throw std::logic_error("failed to decode a Z3 bit-vector numeral"); }
        std::string binary(bits);
        binary.insert(0, expr.get_sort().bv_size() - binary.size(), '0');
        return _context.BitVec.binary(std::move(binary))->expr();
      }
      const char *numeral = Z3_get_numeral_string(expr.ctx(), expr);
      if(!numeral) { throw std::logic_error("failed to decode a Z3 numeral"); }
      if(expr.get_sort().is_int()) { return _context.Int.value(numeral)->expr(); }
      if(expr.get_sort().is_real()) { return _context.Real.value(numeral)->expr(); }
      throw std::logic_error("Z3 produced a numeral with an unsupported sort");
    }

    if(auto enumeration = _encoder.enum_sort(expr.get_sort())) {
      auto index = _encoder.enum_member_index(expr, enumeration);
      return std::make_shared<core::EnumValue>(std::move(enumeration), index, _context)->expr();
    }

    if(!expr.is_app()) { throw std::logic_error("unsupported Z3 expression: " + expr.to_string()); }

    auto kind = expr.decl().decl_kind();
    if(kind == Z3_OP_DT_IS || kind == Z3_OP_DT_RECOGNISER) {
      _require_arity(expr, 1);
      if(auto enumeration = _encoder.enum_sort(expr.arg(0).get_sort())) {
        for(std::size_t i = 0; i < enumeration->members().size(); ++i) {
          ::z3::func_decl recognizer(expr.ctx(), Z3_get_datatype_sort_recognizer(expr.ctx(), expr.arg(0).get_sort(),
                                                                                 static_cast<unsigned>(i)));
          if(::z3::eq(expr.decl(), recognizer)) {
            auto member = std::make_shared<core::EnumValue>(enumeration, i, _context)->expr();
            return _context.eq(decode(expr.arg(0)), std::move(member));
          }
        }
      }
    }
    if(auto operation = _encoder.datatype_operation(expr.decl())) {
      core::DatatypeType datatype(operation->sort, _context);
      if(operation->kind == ExprEncoder::DatatypeOperation::Kind::constructor) {
        return datatype.make(operation->sort->constructors()[operation->constructor].name, _decode_arguments(expr));
      }
      _require_arity(expr, 1);
      auto argument = decode(expr.arg(0));
      if(operation->kind == ExprEncoder::DatatypeOperation::Kind::tester) {
        return datatype.is(operation->sort->constructors()[operation->constructor].name, std::move(argument));
      }
      return datatype.select(operation->sort->constructors()[operation->constructor].fields[operation->field].name,
                             std::move(argument));
    }
    if(auto operation = bit_vector_operation(expr)) {
      return _context.BitVec.apply(operation->first, std::move(operation->second), _decode_arguments(expr));
    }
    if(kind == Z3_OP_UNINTERPRETED) {
      if(expr.num_args() == 0) {
        throw std::logic_error("Z3 produced an unknown constant: " + expr.decl().name().str());
      }
      auto function = _encoder.original_function(expr.decl());
      if(!function) { throw std::logic_error("Z3 produced an unknown function: " + expr.decl().name().str()); }
      return _context.apply(std::move(function), _decode_arguments(expr));
    }

    if(kind == Z3_OP_NOT) {
      _require_arity(expr, 1);
      return _context.Not(decode(expr.arg(0)));
    }
    if(kind == Z3_OP_AND) { return _context.And(_decode_arguments(expr)); }
    if(kind == Z3_OP_OR) { return _context.Or(_decode_arguments(expr)); }
    if(kind == Z3_OP_XOR) { return _context.Xor(_decode_arguments(expr)); }
    if(kind == Z3_OP_IMPLIES) {
      _require_arity(expr, 2);
      return _context.implies(decode(expr.arg(0)), decode(expr.arg(1)));
    }
    if(kind == Z3_OP_ITE) {
      _require_arity(expr, 3);
      return _context.ite(decode(expr.arg(0)), decode(expr.arg(1)), decode(expr.arg(2)));
    }
    if(kind == Z3_OP_EQ || kind == Z3_OP_IFF) { return _context.eq(_decode_arguments(expr)); }
    if(kind == Z3_OP_DISTINCT) { return _context.distinct(_decode_arguments(expr)); }

    if(kind == Z3_OP_ADD) { return _context.add(_decode_arguments(expr)); }
    if(kind == Z3_OP_MUL) { return _context.mul(_decode_arguments(expr)); }
    if(kind == Z3_OP_SUB) {
      if(expr.num_args() == 0) { throw std::logic_error("Z3 produced subtraction without operands"); }
      if(expr.num_args() == 1) { return _context.neg(decode(expr.arg(0))); }
      auto result = decode(expr.arg(0));
      for(unsigned i = 1; i < expr.num_args(); ++i) { result = _context.sub(std::move(result), decode(expr.arg(i))); }
      return result;
    }
    if(kind == Z3_OP_UMINUS) {
      _require_arity(expr, 1);
      return _context.neg(decode(expr.arg(0)));
    }
    if(kind == Z3_OP_DIV || kind == Z3_OP_IDIV) {
      _require_arity(expr, 2);
      return _context.div(decode(expr.arg(0)), decode(expr.arg(1)));
    }
    if(kind == Z3_OP_MOD || kind == Z3_OP_REM) {
      _require_arity(expr, 2);
      return _context.mod(decode(expr.arg(0)), decode(expr.arg(1)));
    }
    if(kind == Z3_OP_ABS) {
      _require_arity(expr, 1);
      return _context.abs(decode(expr.arg(0)));
    }
    if(kind == Z3_OP_TO_REAL) {
      _require_arity(expr, 1);
      return _context.to_real(decode(expr.arg(0)));
    }
    if(kind == Z3_OP_TO_INT) {
      _require_arity(expr, 1);
      return _context.to_int(decode(expr.arg(0)));
    }
    if(kind == Z3_OP_IS_INT) {
      _require_arity(expr, 1);
      return _context.is_int(decode(expr.arg(0)));
    }
    if(kind == Z3_OP_LT || kind == Z3_OP_LE || kind == Z3_OP_GT || kind == Z3_OP_GE) {
      _require_arity(expr, 2);
      auto left = decode(expr.arg(0));
      auto right = decode(expr.arg(1));
      if(kind == Z3_OP_LT) { return _context.lt(std::move(left), std::move(right)); }
      if(kind == Z3_OP_LE) { return _context.le(std::move(left), std::move(right)); }
      if(kind == Z3_OP_GT) { return _context.gt(std::move(left), std::move(right)); }
      return _context.ge(std::move(left), std::move(right));
    }

    if(kind == Z3_OP_SELECT) {
      _require_arity(expr, 2);
      return _context.select(decode(expr.arg(0)), decode(expr.arg(1)));
    }
    if(kind == Z3_OP_STORE) {
      _require_arity(expr, 3);
      return _context.store(decode(expr.arg(0)), decode(expr.arg(1)), decode(expr.arg(2)));
    }
    if(kind == Z3_OP_CONST_ARRAY) {
      _require_arity(expr, 1);
      auto sort = _decode_sort(expr.get_sort());
      auto array = std::dynamic_pointer_cast<core::ArraySort>(sort);
      if(!array) { throw std::logic_error("Z3 constant array has an unsupported sort"); }
      return _context.Array.constant(array->index(), decode(expr.arg(0)));
    }

    throw std::logic_error("unsupported solver-produced Z3 expression: " + expr.to_string());
  }

  core::Sort ExprDecoder::_decode_sort(const ::z3::sort &sort) const {
    if(sort.is_bool()) { return _context.Bool.sort(); }
    if(sort.is_int()) { return _context.Int.sort(); }
    if(sort.is_real()) { return _context.Real.sort(); }
    if(sort.is_bv()) { return _context.BitVec.sort(sort.bv_size()); }
    if(sort.is_array()) {
      return _context.Array.sort(_decode_sort(sort.array_domain()), _decode_sort(sort.array_range()));
    }
    if(auto enumeration = _encoder.enum_sort(sort)) { return enumeration; }
    if(auto array = _encoder.sized_array_sort(sort)) { return array; }
    throw std::logic_error("unsupported Z3 sort produced by quantifier elimination: " + sort.to_string());
  }

  std::vector<core::Expr> ExprDecoder::_decode_arguments(const ::z3::expr &application) {
    std::vector<core::Expr> arguments;
    arguments.reserve(application.num_args());
    for(unsigned i = 0; i < application.num_args(); ++i) { arguments.push_back(decode(application.arg(i))); }
    return arguments;
  }

} // namespace termface::solvers::z3
