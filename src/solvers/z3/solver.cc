// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/solvers/z3/solver.hh"

#include <stdexcept>
#include <string>

#include "termface/core/context.hh"
#include "termface/solvers/z3/model.hh"

#include "expr_decoder.hh"
#include "expr_encoder.hh"

namespace termface::solvers::z3 {

  namespace {

    core::CheckResult _z3_to_check_result(::z3::check_result result) {
      if(result == ::z3::sat) { return core::CheckResult::sat; }
      if(result == ::z3::unsat) { return core::CheckResult::unsat; }
      return core::CheckResult::unknown;
    }

  } // namespace

  //*-- Solver
  Solver::Solver(core::Context &context, bool unsat_cores)
      : core::Solver(context), _context(context), _solver(_z3_context),
        _unsat_cores(unsat_cores),
        _encoder(std::make_unique<ExprEncoder>(context, _z3_context)) {}

  Solver::Solver(core::Context &context, const Solver &src)
      : core::Solver(context), _context(context), _solver(_z3_context),
        _unsat_cores(src._unsat_cores),
        _encoder(std::make_unique<ExprEncoder>(context, _z3_context)) {
    set_timeout(src._timeout_ms);
    std::size_t scope = 0;
    for(std::size_t i = 0; i <= src._assertions.size(); ++i) {
      while(scope < src._scope_limits.size() && src._scope_limits.at(scope) == i) {
        push();
        ++scope;
      }
      if(i < src._assertions.size()) { _assert_internal(src._assertions.at(i)); }
    }
  }

  Solver::~Solver() = default;

  void Solver::set_timeout(unsigned timeout_ms) {
    _timeout_ms = timeout_ms;
    _solver.set("timeout", timeout_ms);
  }

  void Solver::reset() {
    _solver.reset();
    set_timeout(_timeout_ms);
    _assertions.clear();
    _tracked_assertions.clear();
    _scope_limits.clear();
    _invalidate_last_result();
  }

  void Solver::push() {
    _solver.push();
    _scope_limits.push_back(_assertions.size());
    _invalidate_last_result();
  }

  void Solver::pop(std::size_t levels) {
    if(levels > _scope_limits.size()) { throw std::invalid_argument("pop exceeds the current solver scope"); }
    if(levels == 0) { return; }

    auto assertion_count = _scope_limits.at(_scope_limits.size() - levels);
    _solver.pop(static_cast<unsigned>(levels));
    _assertions.erase(_assertions.begin() + static_cast<std::ptrdiff_t>(assertion_count), _assertions.end());
    if(_unsat_cores) {
      _tracked_assertions.erase(_tracked_assertions.begin() + static_cast<std::ptrdiff_t>(assertion_count),
                                _tracked_assertions.end());
    }
    _scope_limits.resize(_scope_limits.size() - levels);
    _invalidate_last_result();
  }

  void Solver::add(core::Expr formula) { _assert_internal(formula); }

  void Solver::add(std::vector<core::Expr> formulas) {
    for(auto &formula: formulas) { _assert_internal(formula); }
  }

  core::CheckResult Solver::check() {
    _invalidate_last_result();
    auto result = _solver.check();
    _last_result = _z3_to_check_result(result);
    if(result == ::z3::sat) { _last_model = _solver.get_model(); }
    if(result == ::z3::unsat && _unsat_cores) { _save_unsat_core({}); }
    return *_last_result;
  }

  core::CheckResult Solver::check(std::vector<core::Expr> assumptions) {
    ::z3::expr_vector z_assumptions(_z3_context);
    std::vector<TrackedExpression> tracked_assumptions;
    if(_unsat_cores) { tracked_assumptions.reserve(assumptions.size()); }

    for(const auto &assumption: assumptions) {
      if(!assumption) { throw std::invalid_argument("assumption is null"); }
      if(!assumption->sort()->equals(_context.Bool.sort())) {
        throw std::invalid_argument("assumption must be Bool");
      }
      auto lowered = _encoder->encode_formula(assumption);
      z_assumptions.push_back(lowered);
      if(_unsat_cores) { tracked_assumptions.push_back({assumption, std::move(lowered)}); }
    }

    _invalidate_last_result();
    auto result = _solver.check(z_assumptions);
    _last_result = _z3_to_check_result(result);
    if(result == ::z3::sat) { _last_model = _solver.get_model(); }
    if(result == ::z3::unsat && _unsat_cores) { _save_unsat_core(tracked_assumptions); }
    return *_last_result;
  }

  core::Model Solver::model() const {
    if(!_last_model) { throw std::logic_error("model is only available after a sat result"); }
    return std::make_shared<Model>(_context, *_last_model, *_encoder);
  }

  std::vector<core::Expr> Solver::unsat_core() const {
    if(!_unsat_cores) { throw std::logic_error("unsat core generation is disabled"); }
    if(!_last_result || *_last_result != core::CheckResult::unsat) {
      throw std::logic_error("unsat core is only available after an unsat result");
    }
    return *_last_unsat_core;
  }

  core::Expr Solver::qe(core::Expr formula) {
    if(!formula) { throw std::invalid_argument("quantifier elimination formula is null"); }
    auto quantified = std::dynamic_pointer_cast<core::QuantifiedExpr>(formula);
    if(!quantified || quantified->quantifier() != core::Quantifier::exists) {
      throw std::invalid_argument("quantifier elimination expects an existentially quantified formula");
    }

    try {
      ::z3::goal goal(_z3_context);
      goal.add(_encoder->encode_formula(formula));
      // QE must preserve the formula for every assignment to its free inputs.
      // Do not use solve-eqs here: it can eliminate a free input and record its
      // value in a model converter, preserving SAT but losing formula equivalence.
      auto eliminate = ::z3::tactic(_z3_context, "simplify") & ::z3::tactic(_z3_context, "qe");
      // Solver parameters do not constrain independent tactics. Bound the entire
      // QE pipeline as well; cancellation follows the existing exception path.
      if(_timeout_ms != 0) { eliminate = ::z3::try_for(eliminate, _timeout_ms); }
      auto result = eliminate(goal);

      ::z3::expr eliminated = _z3_context.bool_val(true);
      if(result.size() == 1) {
        eliminated = result[0].as_expr();
      } else if(result.size() > 1) {
        ::z3::expr_vector alternatives(_z3_context);
        for(unsigned i = 0; i < result.size(); ++i) { alternatives.push_back(result[i].as_expr()); }
        eliminated = ::z3::mk_or(alternatives);
      }

      ExprDecoder decoder(_context, *_encoder);
      return _context.simplify(decoder.decode(eliminated));
    } catch(const ::z3::exception &error) {
      throw std::runtime_error("Z3 quantifier elimination failed: " + std::string(error.msg()));
    }
  }

  std::unique_ptr<core::Solver> Solver::clone() const { return std::unique_ptr<Solver>(new Solver(_context, *this)); }

  void Solver::_assert_internal(const core::Expr &formula) {
    if(!formula) { throw std::invalid_argument("formula is null"); }
    if(!formula->sort()->equals(_context.Bool.sort())) { throw std::invalid_argument("formula must be Bool"); }

    auto lowered = _encoder->encode_formula(formula);
    if(_unsat_cores) {
      auto label = _make_tracking_label();
      _solver.add(lowered, label);
      _tracked_assertions.push_back({formula, std::move(label)});
    } else {
      _solver.add(lowered);
    }
    _assertions.push_back(formula);
    _invalidate_last_result();
  }

  ::z3::expr Solver::_make_tracking_label() {
    auto label = Z3_mk_fresh_const(_z3_context, "termface.assertion", _z3_context.bool_sort());
    return {_z3_context, label};
  }

  void Solver::_invalidate_last_result() {
    _last_model.reset();
    _last_result.reset();
    _last_unsat_core.reset();
  }

  void Solver::_save_unsat_core(const std::vector<TrackedExpression> &assumptions) {
    auto native_core = _solver.unsat_core();
    std::vector<core::Expr> result;
    result.reserve(native_core.size());
    for(unsigned i = 0; i < native_core.size(); ++i) {
      result.push_back(_find_original(native_core[i], assumptions));
    }
    _last_unsat_core = std::move(result);
  }

  core::Expr Solver::_find_original(const ::z3::expr &encoded,
                                    const std::vector<TrackedExpression> &assumptions) const {
    for(const auto &assertion: _tracked_assertions) {
      if(::z3::eq(encoded, assertion.encoded)) { return assertion.original; }
    }
    for(const auto &assumption: assumptions) {
      if(::z3::eq(encoded, assumption.encoded)) { return assumption.original; }
    }
    throw std::logic_error("Z3 returned an unknown expression in the unsat core");
  }

} // namespace termface::solvers::z3
