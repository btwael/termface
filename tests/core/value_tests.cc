// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(ValueEquality, BooleanValuesIgnoreContext) {
      Context first;
      Context second;
      Value first_true = first.Bool.value(true);
      Value second_true = second.Bool.value(true);
      Value second_false = second.Bool.value(false);

      EXPECT_TRUE(first_true->equals(first_true));
      EXPECT_TRUE(first_true->equals(second_true));
      EXPECT_TRUE(second_true->equals(first_true));
      EXPECT_FALSE(first_true->equals(second_false));
      EXPECT_TRUE(first_true->is_bool());
      EXPECT_FALSE(first_true->is_int());
      EXPECT_EQ(first_true->to_string(), "true");
      EXPECT_EQ(second_false->to_string(), "false");
    }

    TEST(ValueEquality, IntegerValuesIgnoreContextButRetainTheirSpelling) {
      Context first;
      Context second;
      Value first_one = first.Int.value("1");
      Value second_one = second.Int.value("1");
      Value second_padded_one = second.Int.value("01");

      EXPECT_TRUE(first_one->equals(second_one));
      EXPECT_TRUE(second_one->equals(first_one));
      EXPECT_FALSE(first_one->equals(second_padded_one));
      EXPECT_TRUE(first_one->is_int());
      EXPECT_FALSE(first_one->is_bool());
      EXPECT_EQ(first_one->to_string(), "1");
    }

    TEST(ValueEquality, DifferentKindsAndNullAreUnequal) {
      Context context;
      Value boolean = context.Bool.value(true);
      Value integer = context.Int.value("1");
      Value null_value;

      EXPECT_FALSE(boolean->equals(integer));
      EXPECT_FALSE(integer->equals(boolean));
      EXPECT_FALSE(boolean->equals(null_value));
      EXPECT_FALSE(integer->equals(null_value));
    }

    TEST(ValueEquality, RealValuesUseExactRationalEquality) {
      Context context;
      Context other;
      auto decimal = context.Real.value("0.125");
      auto fraction = other.Real.value("1/8");
      auto different = context.Real.value("0.126");

      EXPECT_TRUE(decimal->equals(fraction));
      EXPECT_FALSE(decimal->equals(different));
      EXPECT_FALSE(decimal->equals(context.Int.value("0")));
      EXPECT_EQ(fraction->to_string(), "(/ 1.0 8.0)");
      EXPECT_EQ(context.Real.value("-2")->to_string(), "(- 2.0)");
      EXPECT_THROW(context.Real.value("1/0"), std::invalid_argument);
      EXPECT_THROW(context.Real.value("1.2.3"), std::invalid_argument);
    }

    TEST(ValueEquality, EnumValuesUseTheirDeclarationAndMember) {
      Context context;
      Context other_context;
      auto color = context.enumeration("Color", {"red", "green"});
      auto other_color = other_context.enumeration("Color", {"red", "green"});
      auto red = std::dynamic_pointer_cast<Literal>(color.member("red"))->value();
      auto same_red = std::dynamic_pointer_cast<Literal>(color.member("red"))->value();
      auto green = std::dynamic_pointer_cast<Literal>(color.member("green"))->value();
      auto other_red = std::dynamic_pointer_cast<Literal>(other_color.member("red"))->value();

      EXPECT_TRUE(red->equals(same_red));
      EXPECT_FALSE(red->equals(green));
      EXPECT_FALSE(red->equals(other_red));
      EXPECT_TRUE(red->is_enum());
      EXPECT_EQ(red->to_string(), "red");
    }

    TEST(ValueExpressions, ConvertValuesToLiterals) {
      Context context;
      Value integer = context.Int.value("42");

      auto integer_expr = std::dynamic_pointer_cast<Literal>(integer->expr());

      ASSERT_NE(integer_expr, nullptr);
      EXPECT_EQ(integer_expr->value(), integer);
      EXPECT_EQ(context.Bool.value(true)->expr(), context.Bool.True());
      EXPECT_EQ(context.Bool.value(false)->expr(), context.Bool.False());
    }

  } // namespace
} // namespace termface::core
