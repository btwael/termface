// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(ConstantEquality, MatchingConstantsInOneContextAreEqual) {
      Context context;
      Expr first = context.constant("x", context.Int.sort());
      Expr second = context.constant("x", context.Int.sort());
      Expr third = context.constant("x", context.Int.sort());

      EXPECT_TRUE(first->sy_equals(first));
      EXPECT_TRUE(first->sy_equals(second));
      EXPECT_TRUE(second->sy_equals(first));
      EXPECT_TRUE(second->sy_equals(third));
      EXPECT_TRUE(first->sy_equals(third));
    }

    TEST(ConstantEquality, EqualityIsTiedToContextNameAndSort) {
      Context first_context;
      Context second_context;
      Expr reference = first_context.constant("x", first_context.Int.sort());
      Expr different_context = second_context.constant("x", second_context.Int.sort());
      Expr different_name = first_context.constant("y", first_context.Int.sort());
      Expr different_sort = first_context.constant("x", first_context.Bool.sort());

      EXPECT_FALSE(reference->sy_equals(different_context));
      EXPECT_FALSE(reference->sy_equals(different_name));
      EXPECT_FALSE(reference->sy_equals(different_sort));
      EXPECT_TRUE(reference->is_constant());
      EXPECT_FALSE(reference->is_literal());
    }

    TEST(ConstantEquality, OtherExpressionKindsAndNullAreUnequal) {
      Context context;
      Expr constant = context.Bool.constant("x");
      Expr literal = context.Bool.True();
      Expr null_expression;

      EXPECT_FALSE(constant->sy_equals(literal));
      EXPECT_FALSE(constant->sy_equals(null_expression));
    }

    TEST(ConstantCreation, FreshConstantsHaveStableDistinctNames) {
      Context context;
      Expr first = context.fresh_constant("tmp", context.Int.sort());
      Expr second = context.fresh_constant("tmp", context.Int.sort());
      auto first_constant = std::dynamic_pointer_cast<Constant>(first);
      auto second_constant = std::dynamic_pointer_cast<Constant>(second);

      ASSERT_NE(first_constant, nullptr);
      ASSERT_NE(second_constant, nullptr);
      EXPECT_EQ(first_constant->name(), "tmp!0");
      EXPECT_EQ(second_constant->name(), "tmp!1");
      EXPECT_FALSE(first->sy_equals(second));
    }

    TEST(ConstantCreation, FreshConstantsSkipPreviouslyUsedNamesAcrossSorts) {
      Context context;
      context.Int.constant("tmp!0");
      context.Bool.constant("tmp!1");
      context.UF.constant("tmp!2", {context.Int.sort()}, context.Bool.sort());

      auto first = std::dynamic_pointer_cast<Constant>(context.fresh_constant("tmp", context.Bool.sort()));
      auto second = std::dynamic_pointer_cast<Constant>(context.fresh_constant("tmp", context.Int.sort()));

      EXPECT_EQ(first->name(), "tmp!3");
      EXPECT_EQ(second->name(), "tmp!4");
    }

  } // namespace
} // namespace termface::core
