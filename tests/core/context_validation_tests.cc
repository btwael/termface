// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(ContextValidation, CreatesAndValidatesEnumerations) {
      Context context;

      auto color = context.enumeration("Color", {"red", "green", "blue"});

      EXPECT_EQ(color.sort()->name(), "Color");
      EXPECT_EQ(color.member_names(), (std::vector<std::string>{"red", "green", "blue"}));
      EXPECT_TRUE(color.constant("color")->sort()->equals(color.sort()));
      EXPECT_THROW(color.member("yellow"), std::invalid_argument);
      EXPECT_THROW(context.enumeration("", {"red"}), std::invalid_argument);
      EXPECT_THROW(context.enumeration("Empty", {}), std::invalid_argument);
      EXPECT_THROW(context.enumeration("MissingMember", {"red", ""}), std::invalid_argument);
      EXPECT_THROW(context.enumeration("DuplicateMember", {"red", "red"}), std::invalid_argument);
      EXPECT_THROW(context.enumeration("Color", {"cyan", "magenta"}), std::invalid_argument);
    }

    TEST(ContextValidation, RejectsInvalidOperatorDomains) {
      Context context;
      Expr boolean = context.Bool.constant("b");
      Expr integer = context.constant("i", context.Int.sort());

      EXPECT_THROW(context.Not(integer), std::invalid_argument);
      EXPECT_THROW(context.And({}), std::invalid_argument);
      EXPECT_THROW(context.And({boolean, integer}), std::invalid_argument);
      EXPECT_THROW(context.add({}), std::invalid_argument);
      EXPECT_THROW(context.add({boolean}), std::invalid_argument);
      EXPECT_THROW(context.sub(integer, boolean), std::invalid_argument);
    }

    TEST(ContextValidation, RejectsInvalidUninterpretedFunctionApplications) {
      Context context;
      auto function_sort =
              std::make_shared<UFSort>(std::vector<Sort>{context.Int.sort()}, context.Bool.sort(), context);
      Expr function = context.constant("p", function_sort);
      Expr ordinary_constant = context.Bool.constant("b");

      EXPECT_THROW(context.apply(ordinary_constant, {}), std::invalid_argument);
      EXPECT_THROW(context.apply(function, {}), std::invalid_argument);
      EXPECT_THROW(context.apply(function, {context.Bool.True()}), std::invalid_argument);
      EXPECT_NO_THROW(context.apply(function, {context.constant("x", context.Int.sort())}));
    }

    TEST(ContextValidation, CreatesUninterpretedFunctionsThroughTheContext) {
      Context context;
      auto function = context.UF.constant("f", {context.Int.sort()}, context.Bool.sort());
      auto function_sort = std::dynamic_pointer_cast<UFSort>(function->sort());

      ASSERT_NE(function_sort, nullptr);
      ASSERT_EQ(function_sort->domain().size(), 1);
      EXPECT_TRUE(function_sort->domain().front()->equals(context.Int.sort()));
      EXPECT_TRUE(function_sort->range()->equals(context.Bool.sort()));
      EXPECT_THROW(context.UF.sort({}, context.Bool.sort()), std::invalid_argument);
      EXPECT_THROW(context.UF.sort({Sort{}}, context.Bool.sort()), std::invalid_argument);
      EXPECT_THROW(context.UF.sort({context.Int.sort()}, Sort{}), std::invalid_argument);
    }

    TEST(ContextValidation, QuantifiersRequireConstantsAndBooleanFormulas) {
      Context context;
      Expr variable = context.Bool.constant("x");
      Expr integer = context.constant("i", context.Int.sort());

      EXPECT_THROW(context.forall({variable}, integer), std::invalid_argument);
      EXPECT_THROW(context.exists({context.Bool.True()}, variable), std::invalid_argument);
      EXPECT_NO_THROW(context.forall({variable}, variable));
      EXPECT_NO_THROW(context.exists({variable}, context.Not(variable)));
    }

    TEST(ContextValidation, FreshConstantsRejectNullSorts) {
      Context context;
      Sort null_sort;

      EXPECT_THROW(context.fresh_constant("x", null_sort), std::invalid_argument);
    }

    TEST(ContextOperations, ProduceTheExpectedSorts) {
      Context context;
      Expr left = context.constant("left", context.Int.sort());
      Expr right = context.constant("right", context.Int.sort());

      EXPECT_TRUE(context.add(left, right)->sort()->equals(context.Int.sort()));
      EXPECT_TRUE(context.mul(left, right)->sort()->equals(context.Int.sort()));
      EXPECT_TRUE(context.lt(left, right)->sort()->equals(context.Bool.sort()));
      EXPECT_TRUE(context.eq(left, right)->sort()->equals(context.Bool.sort()));
      EXPECT_TRUE(context.ite(context.Bool.True(), left, right)->sort()->equals(context.Int.sort()));
    }

    TEST(ContextOperations, NormalizesSelectedSingletonOperators) {
      Context context;
      auto condition = context.Bool.constant("condition");
      auto integer = context.constant("integer", context.Int.sort());

      EXPECT_EQ(context.And({condition}), condition);
      EXPECT_EQ(context.Or({condition}), condition);
      EXPECT_EQ(context.add({integer}), integer);
      EXPECT_EQ(context.apply(*context.Bool.operators.And, {condition}), condition);
      EXPECT_THROW(context.And({integer}), std::invalid_argument);
      EXPECT_THROW(context.Xor({condition}), std::invalid_argument);
      EXPECT_THROW(context.mul({integer}), std::invalid_argument);
      EXPECT_THROW(context.eq({integer}), std::invalid_argument);
      EXPECT_THROW(context.distinct({integer}), std::invalid_argument);
    }

  } // namespace
} // namespace termface::core
