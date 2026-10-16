// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(FreeVariables, CollectsConstantsAndFunctionSymbolsWithoutDuplicates) {
      Context context;
      auto f = context.UF.constant("f", {context.Int.sort()}, context.Int.sort());
      auto x = context.Int.constant("x");
      auto equivalent_x = context.Int.constant("x");
      auto y = context.Int.constant("y");
      auto formula = context.eq(context.apply(f, {x}), context.add(equivalent_x, y));

      auto variables = context.free_variables(formula);

      ASSERT_EQ(variables.size(), 3);
      EXPECT_TRUE(variables.at(0)->sy_equals(f));
      EXPECT_TRUE(variables.at(1)->sy_equals(x));
      EXPECT_TRUE(variables.at(2)->sy_equals(y));
    }

    TEST(FreeVariables, ExcludesVariablesBoundByNestedQuantifiers) {
      Context context;
      auto x = context.Int.constant("x");
      auto shadow_x = context.Int.constant("x");
      auto y = context.Int.constant("y");
      auto body = context.And(context.gt(x, y), context.exists({shadow_x}, context.gt(shadow_x, y)));
      auto formula = context.forall({x}, body);

      auto variables = context.free_variables(formula);

      ASSERT_EQ(variables.size(), 1);
      EXPECT_TRUE(variables.front()->sy_equals(y));
    }

    TEST(FreeVariables, RejectsNullExpressions) {
      Context context;

      EXPECT_THROW(context.free_variables({}), std::invalid_argument);
    }

  } // namespace
} // namespace termface::core
