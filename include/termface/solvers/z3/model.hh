// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <memory>

#include <z3++.h>
#include "termface/core/model.hh"

namespace termface::solvers::z3 {

  class ExprEncoder;
  class ModelDecoder;

  //*-- Model
  class Model: public core::ModelR {
  public:
    Model(core::Context &context, ::z3::model model, ExprEncoder &encoder);

    ~Model() override;

    //*- getters

    const ::z3::model &native_model() const;

    core::Universe universe(const core::Sort &sort) override;

    //*- methods

    bool defines(const core::Expr &symbol) const override;
    core::Value value(const core::Expr &symbol) const override;
    core::Value eval(const core::Expr &expr) const override;

  private:
    core::Context &_context;
    ::z3::model _model;
    ExprEncoder &_encoder;
    std::unique_ptr<ModelDecoder> _decoder;
  };

} // namespace termface::solvers::z3
