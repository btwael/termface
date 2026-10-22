// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <unordered_map>
#include <vector>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(Substituter, MatchesExpressionsStructurally) {
      Context context;
      Expr pattern = context.Bool.constant("x");
      Expr equivalent = context.Bool.constant("x");
      Expr replacement = context.Bool.constant("y");

      auto result = context.substitute(equivalent, {{pattern, replacement}});

      EXPECT_EQ(result, replacement);
    }

    TEST(Substituter, RebuildsOperatorApplicationsRecursively) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr y = context.Bool.constant("y");
      Expr expression = context.And(x, context.Not(y));
      Expr expected = context.And(context.Bool.True(), context.Not(context.Bool.False()));

      auto result = context.substitute(expression, {{x, context.Bool.True()}, {y, context.Bool.False()}});

      EXPECT_NE(result, expression);
      EXPECT_TRUE(result->sy_equals(expected));
    }

    TEST(Substituter, PreservesUnchangedExpressionObjects) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr y = context.Bool.constant("y");
      Expr unrelated = context.Bool.constant("unrelated");
      Expr expression = context.And(x, context.Not(y));

      auto result = context.substitute(expression, {{unrelated, context.Bool.True()}});

      EXPECT_EQ(result, expression);
    }

    TEST(Substituter, DoesNotSubstituteInsideAReplacement) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr y = context.Bool.constant("y");

      auto result = context.substitute(x, {{x, y}, {y, context.Bool.True()}});

      EXPECT_EQ(result, y);
    }

    TEST(Substituter, ReplacesFunctionsAndArgumentsInUninterpretedApplications) {
      Context context;
      auto function_sort =
              std::make_shared<UFSort>(std::vector<Sort>{context.Int.sort()}, context.Bool.sort(), context);
      Expr first_function = context.constant("p", function_sort);
      Expr second_function = context.constant("q", function_sort);
      Expr first_argument = context.constant("x", context.Int.sort());
      Expr second_argument = context.constant("y", context.Int.sort());
      Expr expression = context.apply(first_function, {first_argument});
      Expr expected = context.apply(second_function, {second_argument});

      auto result =
              context.substitute(expression, {{first_function, second_function}, {first_argument, second_argument}});

      EXPECT_TRUE(result->sy_equals(expected));
    }

    TEST(Substituter, RenamesQuantifiedVariablesAndRewritesTheirFormula) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr y = context.Bool.constant("y");
      Expr free = context.Bool.constant("free");
      Expr expression = context.forall({x}, context.Or(x, free));
      Expr expected = context.forall({y}, context.Or(y, context.Bool.True()));

      auto result = context.substitute(expression, {{x, y}, {free, context.Bool.True()}});

      EXPECT_TRUE(result->sy_equals(expected));
    }

    TEST(Substituter, RejectsNullExpressions) {
      Context context;

      EXPECT_THROW(context.substitute(Expr{}, std::unordered_map<Expr, Expr>{}), std::invalid_argument);
    }

    TEST(Substituter, FreeConstantSubstitutionUsesIdentity) {
      Context context;
      auto x = context.Bool.constant("x");
      auto same_name = context.Bool.constant("x");
      auto expression = context.And(x, same_name);

      auto result = context.substitute_free_constants(expression, {{x, context.Bool.True()}});
      auto application = std::dynamic_pointer_cast<AppExpr>(result);

      ASSERT_NE(application, nullptr);
      EXPECT_EQ(application->arguments()[0], context.Bool.True());
      EXPECT_EQ(application->arguments()[1], same_name);
    }

    TEST(Substituter, FreeConstantSubstitutionRespectsBindings) {
      Context context;
      auto x = context.Bool.constant("x");
      auto free = context.Bool.constant("free");
      auto expression = context.forall({x}, context.Or(x, free));

      auto result =
              context.substitute_free_constants(expression, {{x, context.Bool.False()}, {free, context.Bool.True()}});
      auto quantified = std::dynamic_pointer_cast<QuantifiedExpr>(result);
      ASSERT_NE(quantified, nullptr);
      auto body = std::dynamic_pointer_cast<AppExpr>(quantified->formula());
      ASSERT_NE(body, nullptr);
      EXPECT_EQ(body->arguments()[0], quantified->variables()[0]);
      EXPECT_EQ(body->arguments()[1], context.Bool.True());
    }

    TEST(Substituter, FreeConstantSubstitutionAvoidsCaptureAndIsSimultaneous) {
      Context context;
      auto x = context.Bool.constant("x");
      auto y = context.Bool.constant("y");
      auto expression = context.And(x, context.exists({y}, context.And(x, y)));

      auto result = context.substitute_free_constants(expression, {{x, y}, {y, context.Bool.False()}});
      auto application = std::dynamic_pointer_cast<AppExpr>(result);
      ASSERT_NE(application, nullptr);
      EXPECT_EQ(application->arguments()[0], y);
      auto quantified = std::dynamic_pointer_cast<QuantifiedExpr>(application->arguments()[1]);
      ASSERT_NE(quantified, nullptr);
      EXPECT_NE(quantified->variables()[0], y);
      auto body = std::dynamic_pointer_cast<AppExpr>(quantified->formula());
      ASSERT_NE(body, nullptr);
      EXPECT_EQ(body->arguments()[0], y);
      EXPECT_EQ(body->arguments()[1], quantified->variables()[0]);
    }

  } // namespace
} // namespace termface::core
