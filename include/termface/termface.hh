// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include "termface/core/context.hh"
#include "termface/core/interpolator.hh"
#include "termface/core/solver.hh"

namespace termface {

  //*-- Context
  using Context = core::Context;

  //*-- Sort
  using Sort = core::Sort;

  //*-- Expr
  using Expr = core::Expr;

  //*-- Value
  using Value = core::Value;
  using BitVecValue = core::BitVecValue;
  using FunctionValue = core::FunctionValue;
  using LambdaFunctionValue = core::LambdaFunctionValue;
  using ModelFunctionValue = core::ModelFunctionValue;
  using SizedArrayValue = core::SizedArrayValue;

  //*-- Solver
  using Solver = core::Solver;

  //*-- Interpolator
  using Interpolator = core::Interpolator;
  using InterpolationResult = core::InterpolationResult;

  //*-- Model
  using Model = core::Model;

  //*-- CheckResult
  using CheckResult = core::CheckResult;

} // namespace termface

inline termface::Expr operator!(const termface::Expr &expr) { return expr->context().Not(expr); }
inline termface::Expr operator&&(const termface::Expr &a, const termface::Expr &b) { return a->context().And(a, b); }
inline termface::Expr operator||(const termface::Expr &a, const termface::Expr &b) { return a->context().Or(a, b); }

inline termface::Expr operator<(const termface::Expr &a, const termface::Expr &b) { return a->context().lt(a, b); }
inline termface::Expr operator<=(const termface::Expr &a, const termface::Expr &b) { return a->context().le(a, b); }
inline termface::Expr operator>(const termface::Expr &a, const termface::Expr &b) { return a->context().gt(a, b); }
inline termface::Expr operator>=(const termface::Expr &a, const termface::Expr &b) { return a->context().ge(a, b); }
