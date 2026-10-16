// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(BitVector, PreservesWidthsAndEvaluatesOperations) {
      Context context;
      auto x = context.BitVec.binary("11111011")->expr();
      auto y = context.BitVec.value("3", 8)->expr();

      EXPECT_EQ(context.to_string(x), "#b11111011");
      EXPECT_EQ(context.to_string(x->sort()), "(_ BitVec 8)");
      EXPECT_EQ(context.to_string(context.eval(context.BitVec.apply("bvadd", {x, y}))), "#b11111110");
      EXPECT_EQ(context.to_string(context.eval(context.BitVec.apply("bvsdiv", {x, y}))), "#b11111111");
      EXPECT_EQ(context.to_string(context.eval(context.BitVec.apply("bvsrem", {x, y}))), "#b11111110");
      EXPECT_EQ(context.to_string(context.eval(context.BitVec.apply("bvsmod", {x, y}))), "#b00000001");
      EXPECT_EQ(context.to_string(context.eval(context.BitVec.apply("bvsle", {x, y}))), "true");
      EXPECT_EQ(context.to_string(context.eval(context.BitVec.extract(5, 2, x))), "#b1110");
      EXPECT_EQ(context.to_string(context.BitVec.extract(5, 2, x)), "((_ extract 5 2) #b11111011)");
      EXPECT_EQ(context.to_string(context.eval(context.BitVec.int_to_bv(8, context.Int.value("-5")->expr()))),
                "#b11111011");
      EXPECT_TRUE(context.BitVec.extract(5, 2, x)->sy_equals(context.BitVec.extract(5, 2, x)));
      EXPECT_THROW(context.BitVec.sort(0), std::invalid_argument);
      EXPECT_THROW(context.BitVec.value("256", 8), std::invalid_argument);
      EXPECT_THROW(context.BitVec.extract(8, 0, x), std::invalid_argument);
      EXPECT_THROW(context.BitVec.apply("bvadd", {x, context.BitVec.value("1", 16)->expr()}), std::invalid_argument);
    }

    TEST(BitVector, KeepsLargeValuesExact) {
      Context context;
      auto value = context.BitVec.value("340282366920938463463374607431768211455", 128);
      auto bits = std::dynamic_pointer_cast<BitVecValue>(value);
      ASSERT_TRUE(bits);
      EXPECT_EQ(bits->bits(), std::string(128, '1'));
      EXPECT_EQ(context.to_string(context.eval(context.BitVec.apply("ubv_to_int", {value->expr()}))),
                "340282366920938463463374607431768211455");
    }

  } // namespace
} // namespace termface::core
