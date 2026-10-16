// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    Expr integer(Context &context, std::string value) { return context.Int.value(std::move(value))->expr(); }

    Value value_of(const Expr &expr) {
      auto literal = std::dynamic_pointer_cast<Literal>(expr);
      return literal ? literal->value() : Value{};
    }

    TEST(SizedArray, CreatesSortsConstantsAndValues) {
      Context context;
      auto sort = context.SizedArray.sort(context.Int.sort());
      auto same_sort = context.SizedArray.sort(context.Int.sort());
      auto nested_sort = context.SizedArray.sort(sort);
      auto array = context.SizedArray.constant("array", context.Int.sort());
      auto value = context.SizedArray.value(context.Int.sort(), {context.Int.value("1"), context.Int.value("2")});

      EXPECT_EQ(sort, same_sort);
      EXPECT_TRUE(sort->equals(same_sort));
      EXPECT_TRUE(sort->is_sized_array());
      EXPECT_TRUE(std::dynamic_pointer_cast<SizedArraySort>(nested_sort)->element()->equals(sort));
      EXPECT_TRUE(array->sort()->equals(sort));

      auto sized_value = std::dynamic_pointer_cast<SizedArrayValue>(value);
      ASSERT_NE(sized_value, nullptr);
      EXPECT_EQ(sized_value->size(), 2);
      EXPECT_TRUE(sized_value->element()->equals(context.Int.sort()));
      EXPECT_EQ(sized_value->to_string(), "(SizedArray.value 1 2)");
    }

    TEST(SizedArray, ValidatesSortsValuesAndOperations) {
      Context context;
      auto array = context.SizedArray.constant("array", context.Int.sort());
      auto index = integer(context, "0");
      auto value = integer(context, "1");

      EXPECT_THROW(context.SizedArray.sort({}), std::invalid_argument);
      EXPECT_THROW(context.SizedArray.sort(context.UF.sort({context.Int.sort()}, context.Int.sort())),
                   std::invalid_argument);
      EXPECT_THROW(context.SizedArray.value(context.Int.sort(), {context.Bool.value(true)}), std::invalid_argument);
      EXPECT_THROW(context.SizedArray.select(array, context.Bool.True(), value), std::invalid_argument);
      EXPECT_THROW(context.SizedArray.select(array, index, context.Bool.True()), std::invalid_argument);
      EXPECT_THROW(context.SizedArray.store(array, index, context.Bool.True()), std::invalid_argument);
      EXPECT_THROW(context.SizedArray.size(context.Int.constant("integer")), std::invalid_argument);
    }

    TEST(SizedArray, EvaluatesSelectStoreAndSize) {
      Context context;
      auto array = context.SizedArray.value(context.Int.sort(), {context.Int.value("10"), context.Int.value("20")});
      auto expression = array->expr();
      auto fallback = integer(context, "99");

      EXPECT_TRUE(value_of(context.eval(context.SizedArray.select(expression, integer(context, "0"), fallback)))
                          ->equals(context.Int.value("10")));
      EXPECT_TRUE(value_of(context.eval(context.SizedArray.select(expression, integer(context, "-1"), fallback)))
                          ->equals(context.Int.value("99")));
      EXPECT_TRUE(value_of(context.eval(context.SizedArray.select(expression, integer(context, "2"), fallback)))
                          ->equals(context.Int.value("99")));
      EXPECT_TRUE(value_of(context.eval(context.SizedArray.size(expression)))->equals(context.Int.value("2")));

      auto stored = context.eval(context.SizedArray.store(expression, integer(context, "1"), integer(context, "30")));
      auto stored_value = std::dynamic_pointer_cast<SizedArrayValue>(value_of(stored));
      ASSERT_NE(stored_value, nullptr);
      EXPECT_TRUE(stored_value->elements().at(0)->equals(context.Int.value("10")));
      EXPECT_TRUE(stored_value->elements().at(1)->equals(context.Int.value("30")));

      auto unchanged = context.eval(context.SizedArray.store(expression, integer(context, "2"), integer(context, "30")));
      EXPECT_TRUE(value_of(unchanged)->equals(array));
    }

  } // namespace
} // namespace termface::core
