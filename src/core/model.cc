// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/model.hh"

#include <algorithm>
#include <unordered_map>

#include "termface/core/context.hh"

namespace termface::core {

  namespace {

    struct InterpretationSignature {
      std::vector<Sort> domain;
      Sort range;
    };

    InterpretationSignature signature(const Sort &sort) {
      if(auto function = std::dynamic_pointer_cast<UFSort>(sort)) { return {function->domain(), function->range()}; }
      if(auto array = std::dynamic_pointer_cast<ArraySort>(sort)) { return {{array->index()}, array->element()}; }
      throw std::logic_error("model interpretation is neither a function nor an array");
    }

    InterpretationSignature flattened_signature(const Sort &sort) {
      auto result = signature(sort);
      while(auto array = std::dynamic_pointer_cast<ArraySort>(result.range)) {
        result.domain.push_back(array->index());
        result.range = array->element();
      }
      return result;
    }

    std::shared_ptr<ArraySort> remaining_array(const Sort &sort, std::size_t consumed) {
      Sort remaining = sort;
      if(auto function = std::dynamic_pointer_cast<UFSort>(remaining)) {
        if(consumed < function->domain().size()) { return nullptr; }
        consumed -= function->domain().size();
        remaining = function->range();
      }

      while(consumed > 0) {
        auto array = std::dynamic_pointer_cast<ArraySort>(remaining);
        if(!array) { return nullptr; }
        remaining = array->element();
        --consumed;
      }
      return std::dynamic_pointer_cast<ArraySort>(remaining);
    }

    struct InterpretationEvaluation {
      const ModelState *state;
      InterpretationId interpretation;
      std::vector<Value> arguments;
    };

    thread_local std::vector<InterpretationEvaluation> active_interpretation_evaluations;

    bool same_arguments(const std::vector<Value> &left, const std::vector<Value> &right) {
      if(left.size() != right.size()) { return false; }
      for(std::size_t i = 0; i < left.size(); ++i) {
        if(!left.at(i)->equals(right.at(i))) { return false; }
      }
      return true;
    }

    void validate_arguments(const InterpretationSignature &signature, const std::vector<Value> &arguments) {
      if(arguments.size() != signature.domain.size()) {
        throw std::invalid_argument("argument count does not match interpretation domain");
      }

      for(std::size_t i = 0; i < arguments.size(); ++i) {
        if(!arguments.at(i)) { throw std::invalid_argument("interpretation argument is null"); }
        if(!signature.domain.at(i)->equals(arguments.at(i)->sort())) {
          throw std::invalid_argument("argument sort does not match interpretation domain");
        }
      }
    }

    //*-- InterpretationEvaluationGuard
    class InterpretationEvaluationGuard {
    public:
      InterpretationEvaluationGuard(const ModelState &state, InterpretationId interpretation,
                                    const std::vector<Value> &arguments) {
        auto recursive = std::ranges::any_of(active_interpretation_evaluations, [&](const auto &active) {
          return active.state == &state && active.interpretation == interpretation &&
                 same_arguments(active.arguments, arguments);
        });
        if(recursive) { throw ModelEvaluationError("recursive interpretation evaluation does not make progress"); }
        if(active_interpretation_evaluations.size() >= 256) {
          throw ModelEvaluationError("interpretation evaluation exceeded the recursion limit");
        }
        active_interpretation_evaluations.push_back({&state, interpretation, arguments});
      }

      ~InterpretationEvaluationGuard() { active_interpretation_evaluations.pop_back(); }

      InterpretationEvaluationGuard(const InterpretationEvaluationGuard &) = delete;
      InterpretationEvaluationGuard &operator=(const InterpretationEvaluationGuard &) = delete;
    };

  } // namespace

  //*-- Model
  ModelR::~ModelR() = default;

  //*-- ModelState
  const InterpretationSlot &ModelState::interpretation(InterpretationId id) const {
    if(id >= _interpretations.size()) { throw std::out_of_range("interpretation id is not present in the model"); }
    return _interpretations.at(id);
  }

  Value ModelState::value(InterpretationId id) const {
    const auto &slot = interpretation(id);
    if(!slot.definition.body) { throw std::logic_error("model interpretation is incomplete"); }

    if(auto function_sort = std::dynamic_pointer_cast<UFSort>(slot.definition.sort)) {
      return std::shared_ptr<ModelFunctionValue>(
              new ModelFunctionValue(_context, shared_from_this(), id, std::move(function_sort)));
    }
    if(auto array_sort = std::dynamic_pointer_cast<ArraySort>(slot.definition.sort)) {
      return std::shared_ptr<LambdaArrayValue>(
              new LambdaArrayValue(_context, shared_from_this(), id, std::move(array_sort), {}));
    }
    throw std::logic_error("model interpretation has an unsupported sort");
  }

  std::shared_ptr<FunctionValue> ModelState::function(InterpretationId id) const {
    auto result = std::dynamic_pointer_cast<FunctionValue>(value(id));
    if(!result) { throw std::logic_error("model interpretation is not a function"); }
    return result;
  }

  std::shared_ptr<ArrayValue> ModelState::array(InterpretationId id) const {
    auto result = std::dynamic_pointer_cast<ArrayValue>(value(id));
    if(!result) { throw std::logic_error("model interpretation is not an array"); }
    return result;
  }

  InterpretationId ModelState::reserve_function(Expr internal_symbol, std::shared_ptr<UFSort> sort) {
    if(!sort) { throw std::invalid_argument("function sort is null"); }
    return _reserve(std::move(internal_symbol), std::move(sort));
  }

  InterpretationId ModelState::reserve_array(Expr internal_symbol, std::shared_ptr<ArraySort> sort) {
    if(!sort) { throw std::invalid_argument("array sort is null"); }
    return _reserve(std::move(internal_symbol), std::move(sort));
  }

  void ModelState::define_function(InterpretationId id, std::vector<Expr> parameters, Expr body) {
    if(!std::dynamic_pointer_cast<UFSort>(interpretation(id).definition.sort)) {
      throw std::logic_error("model interpretation is not a function");
    }
    _define(id, std::move(parameters), std::move(body));
  }

  void ModelState::define_array(InterpretationId id, Expr parameter, Expr body) {
    define_array(id, std::vector<Expr>{std::move(parameter)}, std::move(body));
  }

  void ModelState::define_array(InterpretationId id, std::vector<Expr> parameters, Expr body) {
    if(!std::dynamic_pointer_cast<ArraySort>(interpretation(id).definition.sort)) {
      throw std::logic_error("model interpretation is not an array");
    }
    _define(id, std::move(parameters), std::move(body));
  }

  Value ModelState::apply(InterpretationId id, std::vector<Value> arguments) const {
    const auto &definition = interpretation(id).definition;
    if(!definition.body) { throw std::logic_error("model interpretation is incomplete"); }

    if(arguments.size() > definition.parameters.size()) {
      throw std::invalid_argument("argument count exceeds interpretation domain");
    }
    InterpretationSignature supplied_signature;
    supplied_signature.domain.reserve(arguments.size());
    for(std::size_t i = 0; i < arguments.size(); ++i) {
      supplied_signature.domain.push_back(definition.parameters.at(i)->sort());
    }
    validate_arguments(supplied_signature, arguments);

    if(arguments.size() < definition.parameters.size()) {
      auto array_sort = remaining_array(definition.sort, arguments.size());
      if(!array_sort) { throw std::invalid_argument("argument count does not match interpretation domain"); }
      return std::shared_ptr<LambdaArrayValue>(
              new LambdaArrayValue(_context, shared_from_this(), id, std::move(array_sort), std::move(arguments)));
    }

    InterpretationEvaluationGuard evaluation(*this, id, arguments);

    std::unordered_map<Expr, Value> bindings;
    for(std::size_t i = 0; i < arguments.size(); ++i) {
      bindings.emplace(definition.parameters.at(i), arguments.at(i));
    }

    for(InterpretationId dependency = 0; dependency < _interpretations.size(); ++dependency) {
      bindings.emplace(_interpretations.at(dependency).internal_symbol, value(dependency));
    }

    auto result = context().eval(definition.body, std::move(bindings));
    auto literal = std::dynamic_pointer_cast<Literal>(result);
    if(!literal) { throw ModelEvaluationError("model interpretation did not reduce to a value"); }
    if(!definition.body->sort()->equals(literal->value()->sort())) {
      throw ModelEvaluationError("model interpretation produced a value with the wrong sort");
    }

    return literal->value();
  }

  Expr ModelState::instantiate(InterpretationId id, std::vector<Expr> arguments) const {
    const auto &definition = interpretation(id).definition;
    if(arguments.size() != definition.parameters.size()) {
      throw ModelEvaluationError("symbolic application requires a complete interpretation domain");
    }
    // Symbolic recursion cannot be unfolded to a finite expression. The same
    // guard also bounds mutually recursive saved interpretations.
    InterpretationEvaluationGuard evaluation(*this, id, {});
    std::unordered_map<Expr, Expr> substitutions;
    for(std::size_t i = 0; i < arguments.size(); ++i) {
      if(!arguments[i] || !arguments[i]->sort()->equals(definition.parameters[i]->sort())) {
        throw std::invalid_argument("symbolic interpretation argument has the wrong sort");
      }
      substitutions.emplace(definition.parameters[i], std::move(arguments[i]));
    }
    auto body = context().substitute_free_constants(definition.body, std::move(substitutions));
    std::unordered_map<Expr, Value> bindings;
    for(InterpretationId dependency = 0; dependency < _interpretations.size(); ++dependency) {
      bindings.emplace(_interpretations[dependency].internal_symbol, value(dependency));
    }
    return context().eval(std::move(body), std::move(bindings));
  }

  InterpretationId ModelState::_reserve(Expr internal_symbol, Sort sort) {
    if(!internal_symbol) { throw std::invalid_argument("interpretation symbol is null"); }
    if(!sort) { throw std::invalid_argument("interpretation sort is null"); }
    if(!internal_symbol->sort()) { throw std::invalid_argument("interpretation symbol sort is null"); }
    if(!internal_symbol->sort()->equals(sort)) {
      throw std::invalid_argument("interpretation symbol sort does not match its interpretation");
    }
    static_cast<void>(signature(sort));

    auto id = _interpretations.size();
    _interpretations.push_back({std::move(internal_symbol), {std::move(sort), {}, {}}});
    return id;
  }

  void ModelState::_define(InterpretationId id, std::vector<Expr> parameters, Expr body) {
    auto &definition = _interpretations.at(id).definition;
    if(definition.body) { throw std::logic_error("model interpretation is already defined"); }

    auto direct = signature(definition.sort);
    auto flattened = flattened_signature(definition.sort);
    auto matches_signature = [&](const InterpretationSignature &candidate) {
      if(parameters.size() != candidate.domain.size() || !body || !candidate.range->equals(body->sort())) {
        return false;
      }
      for(std::size_t i = 0; i < parameters.size(); ++i) {
        if(!parameters.at(i) || !parameters.at(i)->is_constant() ||
           !candidate.domain.at(i)->equals(parameters.at(i)->sort())) {
          return false;
        }
      }
      return true;
    };

    if(!matches_signature(direct) && !matches_signature(flattened)) {
      throw std::invalid_argument("parameter count does not match interpretation domain");
    }

    definition.parameters = std::move(parameters);
    definition.body = std::move(body);
  }

} // namespace termface::core
