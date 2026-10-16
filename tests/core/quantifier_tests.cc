// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(QuantifierEquality, ComparesQuantifierVariablesAndFormulaStructurally) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr y = context.Bool.constant("y");
      Expr first = context.forall({x}, context.Or(x, context.Bool.False()));
      Expr equivalent = context.forall({context.Bool.constant("x")},
                                       context.Or(context.Bool.constant("x"), context.Bool.False()));
      Expr existential = context.exists({x}, context.Or(x, context.Bool.False()));
      Expr different_variable = context.forall({y}, context.Or(x, context.Bool.False()));
      Expr different_formula = context.forall({x}, context.And(x, context.Bool.True()));

      EXPECT_TRUE(first->sy_equals(equivalent));
      EXPECT_TRUE(equivalent->sy_equals(first));
      EXPECT_FALSE(first->sy_equals(existential));
      EXPECT_FALSE(first->sy_equals(different_variable));
      EXPECT_FALSE(first->sy_equals(different_formula));
      EXPECT_TRUE(first->is_quantified());
      EXPECT_TRUE(first->sort()->equals(context.Bool.sort()));
    }

    TEST(QuantifierEquality, AlphaRenamedAndCrossContextExpressionsAreNotSyntacticallyEqual) {
      Context first_context;
      Context second_context;
      Expr x = first_context.Bool.constant("x");
      Expr y = first_context.Bool.constant("y");
      Expr first = first_context.forall({x}, x);
      Expr alpha_renamed = first_context.forall({y}, y);
      Expr second_x = second_context.Bool.constant("x");
      Expr cross_context = second_context.forall({second_x}, second_x);

      EXPECT_FALSE(first->sy_equals(alpha_renamed));
      EXPECT_FALSE(first->sy_equals(cross_context));
    }

  } // namespace
} // namespace termface::core
