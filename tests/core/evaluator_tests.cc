// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <unordered_map>
#include <vector>

#include "termface/core/context.hh"
#include "termface/core/evaluator.hh"

namespace termface::core {
  namespace {

    Expr integer(Context &context, std::string value) { return context.Int.value(std::move(value))->expr(); }

    TEST(Evaluator, AppliesAssignmentsStructurallyAndFoldsTheResultThroughContext) {
      Context context;
      Expr assigned = context.constant("x", context.Int.sort());
      Expr equivalent = context.constant("x", context.Int.sort());
      Expr expression = context.add(equivalent, integer(context, "2"));

      auto result = context.eval(expression, {{assigned, context.Int.value("3")}});

      EXPECT_TRUE(result->sy_equals(integer(context, "5")));
    }

    TEST(Evaluator, FoldsExactRealArithmeticAndConversions) {
      Context context;
      auto half = context.Real.value("1/2")->expr();
      auto quarter = context.Real.value("0.25")->expr();
      auto sum = context.eval(context.add(half, quarter));
      auto value = std::dynamic_pointer_cast<Literal>(sum);
      ASSERT_NE(value, nullptr);
      EXPECT_TRUE(value->value()->equals(context.Real.value("3/4")));
      EXPECT_EQ(context.eval(context.lt(quarter, half)), context.Bool.True());
      EXPECT_TRUE(context.eval(context.to_int(context.Real.value("-1.3")->expr()))->sy_equals(integer(context, "-2")));
      EXPECT_EQ(context.eval(context.is_int(half)), context.Bool.False());

      auto undefined = context.div(half, context.Real.value("0")->expr());
      EXPECT_TRUE(context.eval(undefined)->sy_equals(undefined));
    }

    TEST(Evaluator, RebuildsUninterpretedFunctionArguments) {
      Context context;
      auto function_sort =
              std::make_shared<UFSort>(std::vector<Sort>{context.Int.sort()}, context.Bool.sort(), context);
      Expr predicate = context.constant("predicate", function_sort);
      Expr x = context.constant("x", context.Int.sort());
      Expr expression = context.apply(predicate, {x});
      Expr expected = context.apply(predicate, {integer(context, "7")});

      auto result = context.eval(expression, {{x, context.Int.value("7")}});

      EXPECT_TRUE(result->sy_equals(expected));
    }

    TEST(Evaluator, BoundVariablesShadowAssignments) {
      Context context;
      Expr x = context.constant("x", context.Int.sort());
      Expr expression = context.forall({x}, context.lt(x, integer(context, "10")));

      auto result = context.eval(expression, {{x, context.Int.value("3")}});

      EXPECT_EQ(result, expression);
    }

    TEST(Evaluator, GroundLambdaApplicationsCanRetainQuantifiedResults) {
      Context context;
      auto x = context.Int.constant("x");
      auto i = context.Int.constant("i");
      auto predicate = context.UF.constant("p", {context.Int.sort()}, context.Bool.sort());
      auto body = context.forall({i}, context.ge(i, x));
      auto application = context.apply(predicate, {integer(context, "0")});
      auto result = context.eval(application, {{predicate, context.lambda({x}, body)}});
      auto quantified = std::dynamic_pointer_cast<QuantifiedExpr>(result);
      ASSERT_NE(quantified, nullptr);
      EXPECT_EQ(quantified->quantifier(), Quantifier::forall);
      EXPECT_TRUE(quantified->formula()->sy_equals(context.ge(quantified->variables()[0], integer(context, "0"))));
      EXPECT_TRUE(context.free_variables(result).empty());
    }

    TEST(Evaluator, ExpandsBooleanQuantifiersWhenTheirUniverseIsSupplied) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr universally_true = context.forall({x}, context.Or(x, context.Not(x)));
      Expr sometimes_true = context.exists({x}, x);
      std::unordered_map<Sort, Universe> universes{{context.Bool.sort(), context.Bool.universe()}};

      auto forall_result = context.eval(universally_true, {}, universes);
      auto exists_result = context.eval(sometimes_true, {}, universes);

      EXPECT_EQ(forall_result, context.Bool.True());
      EXPECT_EQ(exists_result, context.Bool.True());
    }

    TEST(Evaluator, ExpandsEnumQuantifiersUsingTheirFiniteUniverse) {
      Context context;
      auto color = context.enumeration("Color", {"red", "green"});
      auto value = color.constant("value");
      auto formula = context.forall(
              {value}, context.Or(context.eq(value, color.member("red")), context.eq(value, color.member("green"))));
      std::unordered_map<Sort, Universe> universes{{color.sort(), color.universe()}};

      EXPECT_EQ(context.eval(formula, {}, universes), context.Bool.True());
    }

    TEST(Evaluator, LeavesQuantifiersWithoutAnEnumerableUniverse) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr expression = context.forall({x}, context.Or(x, context.Bool.False()));

      Evaluator evaluator(context, {}, {});
      auto result = evaluator.eval(expression);

      EXPECT_EQ(result, expression);
    }

    TEST(Evaluator, DirectEvaluationDoesNotFoldOperators) {
      Context context;
      Expr x = context.constant("x", context.Int.sort());
      Expr expression = context.add(x, integer(context, "2"));
      Evaluator evaluator(context, {{x, context.Int.value("3")}}, {});

      auto result = evaluator.eval(expression);

      auto application = std::dynamic_pointer_cast<OpAppExpr>(result);
      ASSERT_NE(application, nullptr);
      ASSERT_EQ(application->arguments().size(), 2);
      EXPECT_TRUE(application->arguments().front()->sy_equals(integer(context, "3")));
    }

    TEST(Evaluator, RejectsNullExpressions) {
      Context context;
      Evaluator evaluator(context, {}, {});

      EXPECT_THROW(evaluator.eval(Expr{}), std::invalid_argument);
      EXPECT_THROW(context.eval(Expr{}), std::invalid_argument);
    }

  } // namespace
} // namespace termface::core
