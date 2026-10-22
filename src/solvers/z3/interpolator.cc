// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/solvers/z3/interpolator.hh"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>
#include <z3++.h>

#include "termface/core/context.hh"

#include "expr_decoder.hh"
#include "expr_encoder.hh"

namespace termface::solvers::z3 {

  namespace {

    // Validate the entire DAG, including children constructed directly through the public expression classes.
    bool _validate_formula(const core::Expr &formula, core::Context &context) {
      if(!formula) { throw std::invalid_argument("interpolation formula is null"); }
      if(!formula->sort()->equals(context.Bool.sort())) {
        throw std::invalid_argument("interpolation formula must be Bool");
      }

      bool supported = true;
      std::vector<core::Expr> pending{formula};
      std::unordered_set<const core::ExprR *> visited;
      while(!pending.empty()) {
        auto expr = std::move(pending.back());
        pending.pop_back();
        if(!expr) { throw std::invalid_argument("interpolation expression is null"); }
        if(&expr->context() != &context) {
          throw std::invalid_argument("interpolation expressions must belong to the interpolator context");
        }
        if(!visited.insert(expr.get()).second) { continue; }
        if(auto application = std::dynamic_pointer_cast<core::AppExpr>(expr)) {
          pending.insert(pending.end(), application->arguments().begin(), application->arguments().end());
          if(auto uf = std::dynamic_pointer_cast<core::UFAppExpr>(expr)) {
            supported = false;
            pending.push_back(uf->uf());
          }
        }
        if(auto quantified = std::dynamic_pointer_cast<core::QuantifiedExpr>(expr)) {
          supported = false;
          pending.push_back(quantified->formula());
          pending.insert(pending.end(), quantified->variables().begin(), quantified->variables().end());
        }
        if(expr->sort()->is_uf_sort()) { supported = false; }
      }
      return supported;
    }

    bool _contains(const std::vector<core::Expr> &symbols, const core::Expr &symbol) {
      return std::ranges::any_of(symbols, [&symbol](const auto &other) { return symbol->sy_equals(other); });
    }

    // Include constants introduced by encoding, such as defaults for empty sized-array literals.
    ::z3::expr_vector _constants(const ::z3::expr &formula, const ::z3::expr_vector &shared) {
      ::z3::expr_vector constants(formula.ctx());
      std::vector<::z3::expr> pending{formula};
      for(unsigned i = 0; i < shared.size(); ++i) { pending.push_back(shared[i]); }
      std::unordered_set<unsigned> visited;
      while(!pending.empty()) {
        auto expr = pending.back();
        pending.pop_back();
        if(!visited.insert(expr.id()).second) { continue; }
        if(expr.is_quantifier()) {
          throw std::logic_error("Spacer interpolation requires a quantifier-free encoding");
        }
        if(!expr.is_app()) { continue; }
        if(expr.is_const() && expr.decl().decl_kind() == Z3_OP_UNINTERPRETED) { constants.push_back(expr); }
        for(unsigned i = 0; i < expr.num_args(); ++i) { pending.push_back(expr.arg(i)); }
      }
      return constants;
    }

    ::z3::func_decl _fresh_relation(::z3::context &context, const char *prefix, const ::z3::expr_vector &arguments) {
      std::vector<Z3_sort> domain;
      for(unsigned i = 0; i < arguments.size(); ++i) { domain.push_back(arguments[i].get_sort()); }
      auto declaration = Z3_mk_fresh_func_decl(context, prefix, static_cast<unsigned>(domain.size()),
                                               domain.data(), context.bool_sort());
      context.check_error();
      return {context, declaration};
    }

    ::z3::expr _forall(const ::z3::expr_vector &variables, const ::z3::expr &body) {
      return variables.empty() ? body : ::z3::forall(variables, body);
    }

    // get_answer() includes model-converter definitions for predicates removed during preprocessing.
    // A cover alone can be true even when the predicate's interpretation is false.
    std::optional<::z3::expr> _interpretation(const ::z3::expr &answer, const ::z3::func_decl &predicate,
                                              const ::z3::expr_vector &shared) {
      if(answer.is_forall()) { return _interpretation(answer.body(), predicate, shared); }
      if(answer.is_and()) {
        for(unsigned i = 0; i < answer.num_args(); ++i) {
          if(auto result = _interpretation(answer.arg(i), predicate, shared)) { return result; }
        }
      }
      if(!answer.is_eq()) { return std::nullopt; }
      for(unsigned side = 0; side < 2; ++side) {
        auto application = answer.arg(side);
        if(!application.is_app() || !::z3::eq(application.decl(), predicate) ||
           application.num_args() != shared.size()) { continue; }

        auto body = answer.arg(1 - side);
        // Unlike covers, definitions use the enclosing forall's (reversed) de Bruijn order.
        ::z3::expr_vector bindings(answer.ctx());
        for(unsigned index = 0; index < shared.size(); ++index) {
          bool found = false;
          for(unsigned argument = 0; argument < application.num_args(); ++argument) {
            auto variable = application.arg(argument);
            if(variable.is_var() && Z3_get_index_value(answer.ctx(), variable) == index) {
              bindings.push_back(shared[argument]);
              found = true;
              break;
            }
          }
          if(!found) { return std::nullopt; }
        }
        return bindings.empty() ? body : body.substitute(bindings);
      }
      return std::nullopt;
    }

  } // namespace

  core::InterpolationResult Interpolator::interpolate(core::Expr a, core::Expr b) {
    bool supported_a = _validate_formula(a, context());
    bool supported_b = _validate_formula(b, context());

    // Both inputs are validated before handling trivial partitions. Prefer B=false when both are false.
    if(b->sy_equals(context().Bool.False())) { return {core::CheckResult::unsat, context().Bool.True()}; }
    if(a->sy_equals(context().Bool.False())) { return {core::CheckResult::unsat, context().Bool.False()}; }

    if(!supported_a || !supported_b) {
      return {};
    }

    try {
      // Keep encoder caches, Horn rules, and generated symbols local to this call.
      ::z3::context z3_context;
      ExprEncoder encoder(context(), z3_context);
      auto encoded_a = encoder.encode_formula(a);
      auto encoded_b = encoder.encode_formula(b);

      auto symbols_a = context().free_variables(a);
      auto symbols_b = context().free_variables(b);
      std::vector<core::Expr> shared_symbols;
      ::z3::expr_vector shared(z3_context);
      for(const auto &symbol: symbols_a) {
        if(_contains(symbols_b, symbol)) {
          shared_symbols.push_back(symbol);
          shared.push_back(encoder.encode_symbol(*std::dynamic_pointer_cast<core::Constant>(symbol)));
        }
      }

      ::z3::fixedpoint fp(z3_context);
      ::z3::params params(z3_context);
      params.set("engine", "spacer");
      // Preserve the intermediate predicate so Spacer computes its separating invariant.
      params.set("xform.inline_linear", false);
      params.set("xform.inline_eager", false);
      params.set("timeout", _timeout_ms);
      fp.set(params);

      auto predicate = _fresh_relation(z3_context, "termface.interpolant", shared);
      auto error = _fresh_relation(z3_context, "termface.interpolation.error", ::z3::expr_vector(z3_context));
      fp.register_relation(predicate);
      fp.register_relation(error);

      auto relation = predicate(shared);
      // Bind shared arguments even when the encoder simplified them out of one partition.
      auto variables_a = _constants(encoded_a, shared);
      auto variables_b = _constants(encoded_b, shared);
      auto first_rule = _forall(variables_a, ::z3::implies(encoded_a, relation));
      auto second_rule = _forall(variables_b, ::z3::implies(relation && encoded_b, error()));
      fp.add_rule(first_rule, z3_context.str_symbol("A"));
      fp.add_rule(second_rule, z3_context.str_symbol("B"));

      auto query = error();
      auto result = fp.query(query);
      if(result == ::z3::sat) { return {core::CheckResult::sat, nullptr}; }
      if(result == ::z3::unknown) { return {}; }

      auto definition = _interpretation(fp.get_answer(), predicate, shared);
      if(!definition) { return {}; }
      ExprDecoder decoder(context(), encoder);
      auto interpolant = context().simplify(decoder.decode(definition->simplify()));
      for(const auto &symbol: context().free_variables(interpolant)) {
        if(!_contains(shared_symbols, symbol)) { return {}; }
      }

      // Check the decoded formula, not just its native representation, before exposing an interpolant.
      auto encoded_interpolant = encoder.encode_formula(interpolant);
      ::z3::solver verifier(z3_context);
      verifier.set("timeout", _timeout_ms);
      verifier.add(encoded_a && !encoded_interpolant);
      auto implication = verifier.check();
      if(implication != ::z3::unsat) { return {}; }
      verifier.reset();
      verifier.add(encoded_interpolant && encoded_b);
      auto separation = verifier.check();
      if(separation != ::z3::unsat) { return {}; }
      return {core::CheckResult::unsat, std::move(interpolant)};
    } catch(const ::z3::exception &) {
      return {};
    } catch(const std::logic_error &) {
      return {};
    }
  }

} // namespace termface::solvers::z3
