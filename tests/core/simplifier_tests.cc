// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    Expr integer(Context &context, std::string value) { return context.Int.value(std::move(value))->expr(); }

    TEST(Simplifier, AppliesBooleanRulesRecursively) {
      Context context;
      Expr match = context.Bool.constant("match");
      Expr formula = context.Or(context.And(match, context.Bool.False()),
                                context.And(context.Not(match), context.Bool.True()));

      auto result = context.simplify(formula);

      EXPECT_TRUE(result->sy_equals(context.Not(match)));
    }

    TEST(Simplifier, FoldsIntegerLiterals) {
      Context context;
      Expr x = context.constant("x", context.Int.sort());

      auto sum = context.simplify(context.add({integer(context, "12"), x, integer(context, "4")}));
      auto product = context.simplify(context.mul({integer(context, "2"), x, integer(context, "3")}));
      auto difference = context.simplify(context.sub(integer(context, "12"), integer(context, "5")));
      auto comparison = context.simplify(context.lt(integer(context, "2"), integer(context, "3")));

      EXPECT_TRUE(sum->sy_equals(context.add(integer(context, "16"), x)));
      EXPECT_TRUE(product->sy_equals(context.mul(integer(context, "6"), x)));
      EXPECT_TRUE(difference->sy_equals(integer(context, "7")));
      EXPECT_EQ(comparison, context.Bool.True());
    }

    TEST(Simplifier, FlattensAssociativeOperatorsAndRemovesDuplicates) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr y = context.Bool.constant("y");
      Expr expression = context.And({x, context.And(x, y), context.Bool.True()});

      auto result = context.simplify(expression);

      EXPECT_TRUE(result->sy_equals(context.And(x, y)));
    }

    TEST(Simplifier, PreservesNestedEquality) {
      Context context;
      Expr condition = context.Bool.constant("condition");
      Expr value = context.Int.constant("value");
      Expr zero = integer(context, "0");
      Expr expression = context.eq(condition, context.eq(value, zero));

      auto result = context.simplify(expression);

      EXPECT_TRUE(result->sy_equals(expression));
      EXPECT_EQ(context.to_string(result), "(= condition (= value 0))");

      auto application = std::dynamic_pointer_cast<OpAppExpr>(result);
      ASSERT_TRUE(application);

      std::vector<Sort> domain;
      for(const auto &argument: application->arguments()) { domain.push_back(argument->sort()); }
      EXPECT_TRUE(application->$operator()->accepts(domain));
    }

    TEST(Simplifier, PreservesNestedDistinct) {
      Context context;
      Expr left = context.Bool.constant("left");
      Expr middle = context.Bool.constant("middle");
      Expr right = context.Bool.constant("right");
      Expr expression = context.distinct(left, context.distinct(middle, right));

      auto result = context.simplify(expression);

      EXPECT_TRUE(result->sy_equals(expression));
    }

    TEST(Simplifier, EliminatesInvolutiveApplications) {
      Context context;
      Expr x = context.Bool.constant("x");

      EXPECT_EQ(context.simplify(context.Not(context.Not(x))), x);
    }

    TEST(Simplifier, IteEliminationIsOptIn) {
      Context context;
      Expr condition = context.Bool.constant("condition");
      Expr then_case = context.Bool.constant("then");
      Expr else_case = context.Bool.constant("else");
      Expr expression = context.ite(condition, then_case, else_case);

      EXPECT_EQ(context.simplify(expression), expression);

      auto result = context.simplify(expression, {Simplification::ite_elimination});
      auto expected = context.Or(context.And(condition, then_case), context.And(context.Not(condition), else_case));
      EXPECT_TRUE(result->sy_equals(expected));
    }

    TEST(Simplifier, SelectsLiteralIteBranches) {
      Context context;
      Expr then_case = context.constant("then", context.Int.sort());
      Expr else_case = context.constant("else", context.Int.sort());

      auto when_true = context.simplify(context.ite(context.Bool.True(), then_case, else_case),
                                        {Simplification::ite_elimination});
      auto when_false = context.simplify(context.ite(context.Bool.False(), then_case, else_case),
                                         {Simplification::ite_elimination});

      EXPECT_EQ(when_true, then_case);
      EXPECT_EQ(when_false, else_case);
    }

    TEST(Simplifier, MergesNestedQuantifiersAndRemovesUnusedVariables) {
      Context context;
      Expr unused = context.Bool.constant("unused");
      Expr x = context.Bool.constant("x");
      Expr y = context.Bool.constant("y");
      Expr expression = context.forall({unused}, context.forall({x, y}, context.And(x, y)));
      Expr expected = context.forall({x, y}, context.And(x, y));

      auto result = context.simplify(expression);

      EXPECT_TRUE(result->sy_equals(expected));
    }

    TEST(Simplifier, LeavesDisabledRulesAlone) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr expression = context.And(x, context.Bool.True());

      auto result = context.simplify(expression, {Simplification::involutive});

      EXPECT_EQ(result, expression);
    }

    TEST(Simplifier, PreservesUnchangedExpressionObjects) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr y = context.Bool.constant("y");
      Expr expression = context.And(x, y);

      EXPECT_EQ(context.simplify(expression), expression);
    }

    TEST(Simplifier, RejectsNullExpressions) {
      Context context;

      EXPECT_THROW(context.simplify(Expr{}), std::invalid_argument);
    }

  } // namespace
} // namespace termface::core
