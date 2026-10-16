// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(LiteralEquality, EqualityIsNotTiedToContext) {
      Context first;
      Context second;
      Expr first_true = first.Bool.True();
      Expr second_true = second.Bool.True();
      Expr third_true = std::make_shared<Literal>(second.Bool.value(true), second);

      EXPECT_TRUE(first_true->sy_equals(first_true));
      EXPECT_TRUE(first_true->sy_equals(second_true));
      EXPECT_TRUE(second_true->sy_equals(first_true));
      EXPECT_TRUE(second_true->sy_equals(third_true));
      EXPECT_TRUE(first_true->sy_equals(third_true));
      EXPECT_FALSE(first_true->sy_equals(first.Bool.False()));
    }

    TEST(LiteralEquality, IntegerLiteralsUseValueEquality) {
      Context first;
      Context second;
      Expr first_value = std::make_shared<Literal>(first.Int.value("42"), first);
      Expr second_value = std::make_shared<Literal>(second.Int.value("42"), second);
      Expr differently_spelled = std::make_shared<Literal>(second.Int.value("042"), second);

      EXPECT_TRUE(first_value->sy_equals(second_value));
      EXPECT_FALSE(first_value->sy_equals(differently_spelled));
      EXPECT_TRUE(first_value->is_literal());
      EXPECT_FALSE(first_value->is_constant());
      EXPECT_TRUE(first_value->sort()->equals(first.Int.sort()));
    }

    TEST(LiteralEquality, OtherExpressionKindsAndNullAreUnequal) {
      Context context;
      Expr literal = context.Bool.True();
      Expr constant = context.Bool.constant("x");
      Expr null_expression;

      EXPECT_FALSE(literal->sy_equals(constant));
      EXPECT_FALSE(literal->sy_equals(null_expression));
    }

  } // namespace
} // namespace termface::core
