// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <memory>
#include <unordered_map>
#include <vector>
#include <z3++.h>

#include "termface/core/model.hh"

namespace termface::solvers::z3 {

  class ExprEncoder;

  //*-- ModelDecoder
  class ModelDecoder {
  public:
    ModelDecoder(core::Context &context, const ::z3::model &model, ExprEncoder &encoder);

    core::Value decode(const ::z3::expr &value, const core::Sort &sort);
    core::Value function(const ::z3::func_decl &declaration);

  private:
    void _decode_functions();

    core::Sort _decode_sort(const ::z3::sort &sort) const;
    std::shared_ptr<core::UFSort> _decode_function_sort(const ::z3::func_decl &declaration) const;
    core::InterpretationId _reserve(const ::z3::func_decl &declaration);
    core::Expr _decode_term(const ::z3::expr &term, const core::Sort &expected, const std::vector<core::Expr> &bound);
    core::Expr _decode_uninterpreted(const ::z3::expr &term, const core::Sort &expected,
                                     const std::vector<core::Expr> &bound);
    void _decode_function(const ::z3::func_decl &declaration);
    core::Value _decode_array(const ::z3::expr &term, const std::shared_ptr<core::ArraySort> &sort,
                              const std::vector<core::Expr> &bound);
    core::Expr _decode_array_body(const ::z3::expr &term, const std::shared_ptr<core::ArraySort> &sort,
                                  const std::vector<core::Expr> &parameters, std::size_t depth,
                                  const std::vector<core::Expr> &bound);
    core::Expr _decode_array_element(const ::z3::expr &term, const core::Sort &sort,
                                     const std::vector<core::Expr> &parameters, std::size_t depth,
                                     const std::vector<core::Expr> &bound);

    core::Context &_context;
    const ::z3::model &_model;
    ExprEncoder &_encoder;
    std::shared_ptr<core::ModelState> _state;
    std::unordered_map<unsigned, core::InterpretationId> _function_ids;
    std::unordered_map<unsigned, core::InterpretationId> _array_ids;
    std::vector<::z3::func_decl> _declarations;
    bool _functions_decoding = false;
    bool _functions_decoded = false;
  };

} // namespace termface::solvers::z3
