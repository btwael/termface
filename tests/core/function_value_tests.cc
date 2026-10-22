// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <vector>

#include "termface/core/context.hh"
#include "termface/core/model.hh"

namespace termface::core {
  namespace {

    Expr integer(Context &context, std::string value) { return context.Int.value(std::move(value))->expr(); }

    std::shared_ptr<UFSort> int_function_sort(Context &context) {
      return std::dynamic_pointer_cast<UFSort>(context.UF.sort({context.Int.sort()}, context.Int.sort()));
    }

    TEST(FunctionValue, AppliesModelBodiesAndExposesTheirDefinition) {
      Context context;
      auto sort = int_function_sort(context);
      auto symbol = context.constant("$f", sort);
      auto parameter = context.constant("x", context.Int.sort());
      auto state = std::make_shared<ModelState>(context);
      auto id = state->reserve_function(symbol, sort);
      auto body = context.add(parameter, integer(context, "1"));
      state->define_function(id, {parameter}, body);

      auto function = std::dynamic_pointer_cast<ModelFunctionValue>(state->function(id));
      ASSERT_NE(function, nullptr);
      auto result = function->apply({context.Int.value("4")});
      auto argument = context.constant("argument", context.Int.sort());
      auto instantiated = function->instantiate({argument});

      EXPECT_TRUE(function->is_function());
      EXPECT_EQ(function->arity(), 1);
      EXPECT_TRUE(function->domain().front()->equals(context.Int.sort()));
      EXPECT_TRUE(function->range()->equals(context.Int.sort()));
      EXPECT_EQ(function->parameters().front(), parameter);
      EXPECT_EQ(function->body(), body);
      EXPECT_TRUE(instantiated->sy_equals(context.add(argument, integer(context, "1"))));
      EXPECT_TRUE(result->equals(context.Int.value("5")));
      EXPECT_EQ(function->to_string(), "(lambda ((x Int)) (+ x 1))");
    }

    TEST(FunctionValue, ConstructsAndInstantiatesStandaloneLambdas) {
      Context context;
      auto parameter = context.constant("x", context.Int.sort());
      auto argument = context.constant("datapoint", context.Int.sort());
      auto one = integer(context, "1");
      auto function = context.lambda({parameter}, context.add(parameter, one));

      auto instantiated = function->instantiate({argument});

      EXPECT_TRUE(instantiated->sy_equals(context.add(argument, one)));
      EXPECT_TRUE(function->apply({context.Int.value("4")})->equals(context.Int.value("5")));
      EXPECT_EQ(function->to_string(), "(lambda ((x Int)) (+ x 1))");
    }

    TEST(FunctionValue, InstantiatesQuantifiedBodiesWithoutMergingSameNamedVariables) {
      Context context;
      auto parameter = context.Bool.constant("x");
      auto bound = context.Bool.constant("x");
      auto argument = context.Bool.constant("argument");
      auto body = context.exists({bound}, context.And(parameter, bound));
      auto lambda = context.lambda({parameter}, body);
      auto sort = std::dynamic_pointer_cast<UFSort>(lambda->sort());
      auto state = std::make_shared<ModelState>(context);
      auto id = state->reserve_function(context.constant("p", sort), sort);
      state->define_function(id, {parameter}, body);

      for(const auto &function: std::vector<Value>{lambda, state->function(id)}) {
        auto result = std::dynamic_pointer_cast<FunctionValue>(function)->instantiate({argument});
        auto quantified = std::dynamic_pointer_cast<QuantifiedExpr>(result);
        ASSERT_NE(quantified, nullptr);
        auto application = std::dynamic_pointer_cast<AppExpr>(quantified->formula());
        ASSERT_NE(application, nullptr);
        EXPECT_EQ(application->arguments()[0], argument);
        EXPECT_EQ(application->arguments()[1], quantified->variables()[0]);
        EXPECT_NE(quantified->variables()[0], argument);
      }
    }

    TEST(FunctionValue, ValidatesStandaloneLambdaDefinitions) {
      Context context;
      Context other_context;
      auto parameter = context.constant("x", context.Int.sort());
      auto other_parameter = other_context.constant("x", other_context.Int.sort());

      EXPECT_THROW(context.lambda({}, parameter), std::invalid_argument);
      EXPECT_THROW(context.lambda({Expr{}}, parameter), std::invalid_argument);
      EXPECT_THROW(context.lambda({integer(context, "1")}, parameter), std::invalid_argument);
      EXPECT_THROW(context.lambda({other_parameter}, parameter), std::invalid_argument);
      EXPECT_THROW(context.lambda({parameter}, Expr{}), std::invalid_argument);
      EXPECT_THROW(context.lambda({parameter}, other_parameter), std::invalid_argument);
    }

    TEST(FunctionValue, ValidatesApplicationArguments) {
      Context context;
      auto sort = int_function_sort(context);
      auto symbol = context.constant("$f", sort);
      auto parameter = context.constant("x", context.Int.sort());
      auto state = std::make_shared<ModelState>(context);
      auto id = state->reserve_function(symbol, sort);
      state->define_function(id, {parameter}, parameter);
      auto function = state->function(id);

      EXPECT_THROW(function->apply({}), std::invalid_argument);
      EXPECT_THROW(function->apply({Value{}}), std::invalid_argument);
      EXPECT_THROW(function->apply({context.Bool.value(true)}), std::invalid_argument);
      EXPECT_NO_THROW(function->apply({context.Int.value("1")}));
    }

    TEST(FunctionValue, ResolvesDependenciesThroughTheSharedModelState) {
      Context context;
      auto sort = int_function_sort(context);
      auto g_symbol = context.constant("$g", sort);
      auto f_symbol = context.constant("$f", sort);
      auto state = std::make_shared<ModelState>(context);
      auto g_id = state->reserve_function(g_symbol, sort);
      auto f_id = state->reserve_function(f_symbol, sort);
      auto g_parameter = context.constant("gx", context.Int.sort());
      auto f_parameter = context.constant("fx", context.Int.sort());

      state->define_function(g_id, {g_parameter}, context.add(g_parameter, integer(context, "1")));
      state->define_function(f_id, {f_parameter}, context.apply(g_symbol, {f_parameter}));

      auto result = state->function(f_id)->apply({context.Int.value("4")});

      EXPECT_TRUE(result->equals(context.Int.value("5")));
    }

    TEST(FunctionValue, EqualityUsesModelStateAndFunctionIdentity) {
      Context context;
      auto sort = int_function_sort(context);
      auto state = std::make_shared<ModelState>(context);
      auto first_parameter = context.constant("x", context.Int.sort());
      auto second_parameter = context.constant("y", context.Int.sort());
      auto first_id = state->reserve_function(context.constant("$f", sort), sort);
      auto second_id = state->reserve_function(context.constant("$g", sort), sort);
      state->define_function(first_id, {first_parameter}, first_parameter);
      state->define_function(second_id, {second_parameter}, second_parameter);

      auto first = state->function(first_id);
      auto same = state->function(first_id);
      auto second = state->function(second_id);

      EXPECT_TRUE(first->equals(same));
      EXPECT_TRUE(same->equals(first));
      EXPECT_FALSE(first->equals(second));
      EXPECT_FALSE(first->equals(context.Int.value("1")));
    }

    TEST(FunctionValue, EvaluatorAppliesAssignedFunctionValues) {
      Context context;
      auto sort = int_function_sort(context);
      auto internal_symbol = context.constant("$f", sort);
      auto public_symbol = context.constant("f", sort);
      auto parameter = context.constant("x", context.Int.sort());
      auto state = std::make_shared<ModelState>(context);
      auto id = state->reserve_function(internal_symbol, sort);
      state->define_function(id, {parameter}, context.add(parameter, integer(context, "2")));

      auto result = context.eval(context.apply(public_symbol, {integer(context, "3")}),
                                 {{public_symbol, state->function(id)}});

      auto literal = std::dynamic_pointer_cast<Literal>(result);
      ASSERT_NE(literal, nullptr);
      EXPECT_TRUE(literal->value()->equals(context.Int.value("5")));
    }

    TEST(FunctionValue, EvaluatorInstantiatesAssignedFunctionValuesWithSymbolicArguments) {
      Context context;
      auto predicate = context.UF.constant("p", {context.Int.sort()}, context.Bool.sort());
      auto parameter = context.constant("x", context.Int.sort());
      auto datapoint = context.constant("datapoint", context.Int.sort());
      auto zero = integer(context, "0");
      auto interpretation = context.lambda({parameter}, context.gt(parameter, zero));

      auto result = context.eval(context.apply(predicate, {datapoint}), {{predicate, interpretation}});

      EXPECT_TRUE(result->sy_equals(context.gt(datapoint, zero)));
    }

    TEST(FunctionValue, SymbolicInstantiationDoesNotExpandDependencies) {
      Context context;
      auto sort = int_function_sort(context);
      auto f = context.constant("f", sort);
      auto g = context.constant("g", sort);
      auto parameter = context.constant("x", context.Int.sort());
      auto datapoint = context.constant("datapoint", context.Int.sort());
      auto f_value = context.lambda({parameter}, context.apply(g, {parameter}));
      auto g_value = context.lambda({parameter}, context.add(parameter, integer(context, "1")));

      auto result = context.eval(context.apply(f, {datapoint}), {{f, f_value}, {g, g_value}});

      EXPECT_TRUE(result->sy_equals(context.apply(g, {datapoint})));
    }

    TEST(FunctionValue, ReportsNonProgressingRecursion) {
      Context context;
      auto sort = int_function_sort(context);
      auto symbol = context.constant("$f", sort);
      auto parameter = context.constant("x", context.Int.sort());
      auto state = std::make_shared<ModelState>(context);
      auto id = state->reserve_function(symbol, sort);
      state->define_function(id, {parameter}, context.apply(symbol, {parameter}));

      EXPECT_THROW(state->function(id)->apply({context.Int.value("1")}), ModelEvaluationError);
    }

  } // namespace
} // namespace termface::core
