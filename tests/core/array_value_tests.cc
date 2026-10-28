// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>

#include "termface/core/context.hh"
#include "termface/core/model.hh"

namespace termface::core {
  namespace {

    Expr integer(Context &context, std::string value) { return context.Int.value(std::move(value))->expr(); }

    Value value_of(const Expr &expr) {
      auto literal = std::dynamic_pointer_cast<Literal>(expr);
      return literal ? literal->value() : nullptr;
    }

    TEST(ArrayContext, CreatesAndValidatesArrayOperations) {
      Context context;
      auto sort = context.Array.sort(context.Int.sort(), context.Bool.sort());
      auto array = context.Array.constant("a", context.Int.sort(), context.Bool.sort());

      EXPECT_TRUE(sort->is_array());
      EXPECT_TRUE(array->sort()->equals(sort));
      EXPECT_TRUE(context.select(array, integer(context, "0"))->sort()->equals(context.Bool.sort()));
      EXPECT_TRUE(context.store(array, integer(context, "0"), context.Bool.True())->sort()->equals(sort));
      EXPECT_TRUE(context.Array.constant(context.Int.sort(), context.Bool.False())->sort()->equals(sort));

      EXPECT_THROW(context.Array.sort({}, context.Bool.sort()), std::invalid_argument);
      EXPECT_THROW(context.Array.sort(context.Int.sort(), {}), std::invalid_argument);
      EXPECT_THROW(context.select(array, context.Bool.True()), std::invalid_argument);
      EXPECT_THROW(context.store(array, integer(context, "0"), integer(context, "1")), std::invalid_argument);
    }

    TEST(ArrayValue, UsesOneLambdaRepresentationForConstantsAndStores) {
      Context context;
      auto zero = integer(context, "0");
      auto two = integer(context, "2");
      auto three = integer(context, "3");
      auto ten = integer(context, "10");

      auto constant = context.Array.constant(context.Int.sort(), zero);
      auto stored = context.store(constant, two, ten);
      auto array = std::dynamic_pointer_cast<ArrayValue>(value_of(context.eval(stored)));

      ASSERT_NE(array, nullptr);
      EXPECT_TRUE(array->is_array());
      EXPECT_TRUE(array->index()->equals(context.Int.sort()));
      EXPECT_TRUE(array->element()->equals(context.Int.sort()));
      EXPECT_TRUE(array->select(context.Int.value("2"))->equals(context.Int.value("10")));
      EXPECT_TRUE(array->select(context.Int.value("3"))->equals(context.Int.value("0")));

      auto lambda = std::dynamic_pointer_cast<LambdaArrayValue>(array);
      ASSERT_NE(lambda, nullptr);
      EXPECT_TRUE(lambda->parameter()->sort()->equals(context.Int.sort()));
      EXPECT_TRUE(lambda->body()->sort()->equals(context.Int.sort()));
    }

    TEST(ArrayValue, AppliesDefinitionsThroughSharedModelState) {
      Context context;
      auto sort = std::dynamic_pointer_cast<ArraySort>(context.Array.sort(context.Int.sort(), context.Int.sort()));
      auto state = std::make_shared<ModelState>(context);
      auto symbol = context.constant("$array", sort);
      auto index = context.constant("i", context.Int.sort());
      auto id = state->reserve_array(symbol, sort);
      state->define_array(id, index, context.add(index, integer(context, "1")));

      auto array = std::dynamic_pointer_cast<LambdaArrayValue>(state->array(id));

      ASSERT_NE(array, nullptr);
      EXPECT_TRUE(array->select(context.Int.value("4"))->equals(context.Int.value("5")));
      EXPECT_EQ(array->parameter(), index);
      EXPECT_EQ(array->to_string(), "(lambda ((i Int)) (+ i 1))");
      EXPECT_THROW(array->select(context.Bool.value(true)), std::invalid_argument);
    }

    TEST(ArrayValue, RepresentsArrayValuedFunctionsAsPartialInterpretations) {
      Context context;
      auto array_sort = context.Array.sort(context.Int.sort(), context.Int.sort());
      auto function_sort = std::dynamic_pointer_cast<UFSort>(context.UF.sort({context.Int.sort()}, array_sort));
      auto function_symbol = context.constant("$function", function_sort);
      auto function_parameter = context.constant("x", context.Int.sort());
      auto array_parameter = context.constant("i", context.Int.sort());
      auto state = std::make_shared<ModelState>(context);
      auto id = state->reserve_function(function_symbol, function_sort);
      state->define_function(id, {function_parameter, array_parameter},
                             context.add(function_parameter, array_parameter));

      auto function = state->function(id);
      auto result = function->apply({context.Int.value("2")});
      auto array = std::dynamic_pointer_cast<ArrayValue>(result);

      ASSERT_NE(array, nullptr);
      EXPECT_TRUE(array->select(context.Int.value("3"))->equals(context.Int.value("5")));
      EXPECT_THROW(function->apply({context.Int.value("2"), context.Int.value("3")}), std::invalid_argument);
      EXPECT_EQ(function->to_string(), "(lambda ((x Int)) (lambda ((i Int)) (+ x i)))");
    }

    TEST(ArrayValue, RepresentsNestedArraysAsSuccessiveLambdaApplications) {
      Context context;
      auto inner_sort = context.Array.sort(context.Bool.sort(), context.Int.sort());
      auto outer_sort = std::dynamic_pointer_cast<ArraySort>(context.Array.sort(context.Int.sort(), inner_sort));
      auto outer_index = context.constant("i", context.Int.sort());
      auto inner_index = context.constant("b", context.Bool.sort());
      auto state = std::make_shared<ModelState>(context);
      auto id = state->reserve_array(context.constant("$nested", outer_sort), outer_sort);
      state->define_array(id, {outer_index, inner_index}, context.ite(inner_index, outer_index, integer(context, "0")));

      auto inner = std::dynamic_pointer_cast<ArrayValue>(state->array(id)->select(context.Int.value("7")));

      ASSERT_NE(inner, nullptr);
      EXPECT_TRUE(inner->index()->equals(context.Bool.sort()));
      EXPECT_TRUE(inner->select(context.Bool.value(true))->equals(context.Int.value("7")));
      EXPECT_TRUE(inner->select(context.Bool.value(false))->equals(context.Int.value("0")));
      EXPECT_EQ(state->array(id)->to_string(), "(lambda ((i Int)) (lambda ((b Bool)) (ite b i 0)))");
    }

    TEST(ArrayValue, RepresentsNestedConstantArraysWithoutASecondSyntheticParameter) {
      Context context;
      auto inner = context.Array.constant(context.Bool.sort(), integer(context, "3"));
      auto outer = context.Array.constant(context.Int.sort(), inner);

      auto outer_value = std::dynamic_pointer_cast<ArrayValue>(value_of(context.eval(outer)));
      ASSERT_NE(outer_value, nullptr);
      auto inner_value = std::dynamic_pointer_cast<ArrayValue>(outer_value->select(context.Int.value("1")));

      ASSERT_NE(inner_value, nullptr);
      EXPECT_TRUE(inner_value->select(context.Bool.value(false))->equals(context.Int.value("3")));
      EXPECT_NO_THROW(outer_value->to_string());
    }

    TEST(ArrayValue, DoesNotInferExtensionalDisequalityFromDifferentIdentities) {
      Context context;
      auto first = context.eval(context.Array.constant(context.Int.sort(), integer(context, "0")));
      auto second = context.eval(context.Array.constant(context.Int.sort(), integer(context, "0")));

      EXPECT_TRUE(std::dynamic_pointer_cast<Literal>(context.eval(context.eq(first, first))));
      EXPECT_TRUE(std::dynamic_pointer_cast<OpAppExpr>(context.eval(context.eq(first, second))));
      EXPECT_TRUE(std::dynamic_pointer_cast<OpAppExpr>(context.eval(context.distinct(first, second))));
    }

    TEST(ArrayValue, SymbolicReadsCloseSavedFunctionDependencies) {
      Context context;
      auto sort = std::dynamic_pointer_cast<ArraySort>(context.Array.sort(context.Int.sort(), context.Int.sort()));
      auto state = std::make_shared<ModelState>(context);
      auto f = context.UF.constant("$f", {context.Int.sort()}, context.Int.sort());
      auto function = state->reserve_function(f, std::static_pointer_cast<UFSort>(f->sort()));
      auto x = context.Int.constant("x");
      state->define_function(function, {x}, context.add(x, integer(context, "1")));
      auto id = state->reserve_array(context.constant("$array", sort), sort);
      state->define_array(id, x, context.apply(f, {x}));
      auto i = context.Int.constant("i");
      auto read = state->array(id)->select(i);
      EXPECT_EQ(context.free_variables(read), (std::vector<Expr>{i}));
      auto evaluated = value_of(context.eval(read, {{i, context.Int.value("4")}}));
      ASSERT_NE(evaluated, nullptr);
      EXPECT_TRUE(evaluated->equals(context.Int.value("5")));
      auto through_evaluator = context.eval(context.select(state->array(id)->expr(), i));
      EXPECT_TRUE(through_evaluator->sy_equals(read));
    }

    TEST(ArrayValue, SymbolicReadsPreserveCapturedArgumentsAndStores) {
      Context context;
      auto array_sort = context.Array.sort(context.Int.sort(), context.Int.sort());
      auto function_sort = std::dynamic_pointer_cast<UFSort>(context.UF.sort({context.Int.sort()}, array_sort));
      auto state = std::make_shared<ModelState>(context);
      auto id = state->reserve_function(context.constant("$f", function_sort), function_sort);
      auto x = context.Int.constant("x");
      auto i = context.Int.constant("i");
      state->define_function(id, {x, i}, context.add(x, i));
      auto array = std::dynamic_pointer_cast<ArrayValue>(state->function(id)->apply({context.Int.value("7")}));
      auto stored =
              value_of(context.eval(context.store(array->expr(), integer(context, "-100"), integer(context, "42"))));
      auto read = std::static_pointer_cast<ArrayValue>(stored)->select(i);
      EXPECT_TRUE(value_of(context.eval(read, {{i, context.Int.value("-100")}}))->equals(context.Int.value("42")));
      EXPECT_TRUE(value_of(context.eval(read, {{i, context.Int.value("3")}}))->equals(context.Int.value("10")));
      EXPECT_THROW(array->select(context.Bool.True()), std::invalid_argument);
    }

    TEST(ArrayValue, RejectsSymbolicExpansionOfRecursiveSavedInterpretations) {
      Context context;
      auto sort = std::dynamic_pointer_cast<ArraySort>(context.Array.sort(context.Int.sort(), context.Int.sort()));
      auto state = std::make_shared<ModelState>(context);
      auto symbol = context.constant("$array", sort);
      auto id = state->reserve_array(symbol, sort);
      auto i = context.Int.constant("i");
      state->define_array(id, i, context.select(symbol, i));
      EXPECT_THROW(state->array(id)->select(i), ModelEvaluationError);
    }

  } // namespace
} // namespace termface::core
