// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <vector>
#include <z3++.h>
#include "termface/core/expr.hh"

namespace termface::core {
  class Context;
}

namespace termface::solvers::z3 {

  class ExprEncoder;

  //*-- ExprDecoder
  /// Decodes solver-produced terms that only use constructs supported by the core.
  class ExprDecoder {
  public:
    ExprDecoder(core::Context &context, ExprEncoder &encoder) : _context(context), _encoder(encoder) {}

    core::Expr decode(const ::z3::expr &expr);

  private:
    core::Sort _decode_sort(const ::z3::sort &sort) const;
    std::vector<core::Expr> _decode_arguments(const ::z3::expr &application);

    core::Context &_context;
    ExprEncoder &_encoder;
  };

} // namespace termface::solvers::z3
