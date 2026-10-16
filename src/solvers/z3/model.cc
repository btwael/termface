// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/solvers/z3/model.hh"

#include <stdexcept>
#include <utility>

#include "expr_encoder.hh"
#include "model_decoder.hh"
#include "termface/core/context.hh"

namespace termface::solvers::z3 {

  //*-- Model
  Model::Model(core::Context &context, ::z3::model model, ExprEncoder &encoder)
      : core::ModelR(context), _context(context), _model(std::move(model)), _encoder(encoder),
        _decoder(std::make_unique<ModelDecoder>(_context, _model, _encoder)) {}

  Model::~Model() = default;

  const ::z3::model &Model::native_model() const { return _model; }

  core::Universe Model::universe(const core::Sort &sort) {
    if(!sort) { throw std::invalid_argument("sort is null"); }
    if(std::dynamic_pointer_cast<core::BoolSort>(sort)) { return _context.Bool.universe(); }
    if(std::dynamic_pointer_cast<core::IntSort>(sort)) { return _context.Int.universe(); }
    if(std::dynamic_pointer_cast<core::BitVecSort>(sort)) { return std::make_shared<core::BitVecUniverse>(sort); }
    if(auto enumeration = std::dynamic_pointer_cast<core::EnumSort>(sort)) {
      std::vector<core::Value> values;
      values.reserve(enumeration->members().size());
      for(std::size_t i = 0; i < enumeration->members().size(); ++i) {
        values.push_back(std::make_shared<core::EnumValue>(enumeration, i, _context));
      }
      return std::make_shared<core::EnumUniverse>(enumeration, std::move(values));
    }
    throw std::logic_error("universe is not available for the requested sort");
  }

  bool Model::defines(const core::Expr &symbol) const {
    auto constant = std::dynamic_pointer_cast<core::Constant>(symbol);
    if(!constant) { return false; }

    if(auto function_sort = std::dynamic_pointer_cast<core::UFSort>(constant->sort())) {
      return _model.has_interp(_encoder.encode_function(*constant, *function_sort));
    }

    return _model.has_interp(_encoder.encode_symbol(*constant).decl());
  }

  core::Value Model::value(const core::Expr &symbol) const {
    auto constant = std::dynamic_pointer_cast<core::Constant>(symbol);
    if(!constant) { throw std::invalid_argument("value expects a constant symbol"); }

    if(auto function_sort = std::dynamic_pointer_cast<core::UFSort>(constant->sort())) {
      auto declaration = _encoder.encode_function(*constant, *function_sort);
      if(!_model.has_interp(declaration)) { throw std::logic_error("function has no model interpretation"); }
      return _decoder->function(declaration);
    }

    return eval(symbol);
  }

  core::Value Model::eval(const core::Expr &expr) const {
    if(!expr) { throw std::invalid_argument("expression is null"); }
    auto evaluated = _model.eval(_encoder.encode(expr), true);
    return _decoder->decode(evaluated, expr->sort());
  }

} // namespace termface::solvers::z3
