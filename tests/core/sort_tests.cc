// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(SortEquality, BuiltinSortsAreStructuralAcrossContexts) {
      Context first;
      Context second;

      EXPECT_TRUE(first.Bool.sort()->equals(first.Bool.sort()));
      EXPECT_TRUE(first.Bool.sort()->equals(second.Bool.sort()));
      EXPECT_TRUE(second.Bool.sort()->equals(first.Bool.sort()));
      EXPECT_TRUE(first.Int.sort()->equals(second.Int.sort()));
      EXPECT_TRUE(first.Real.sort()->equals(second.Real.sort()));
      EXPECT_FALSE(first.Bool.sort()->equals(first.Int.sort()));
      EXPECT_FALSE(first.Int.sort()->equals(first.Bool.sort()));
      EXPECT_FALSE(first.Int.sort()->equals(first.Real.sort()));
    }

    TEST(SortEquality, UninterpretedFunctionSortsAreStructural) {
      Context first;
      Context second;
      auto first_sort = std::make_shared<UFSort>(std::vector<Sort>{first.Int.sort()}, first.Bool.sort(), first);
      auto equivalent = std::make_shared<UFSort>(std::vector<Sort>{second.Int.sort()}, second.Bool.sort(), second);
      auto wrong_domain = std::make_shared<UFSort>(std::vector<Sort>{second.Bool.sort()}, second.Bool.sort(), second);
      auto wrong_range = std::make_shared<UFSort>(std::vector<Sort>{second.Int.sort()}, second.Int.sort(), second);

      EXPECT_TRUE(first_sort->equals(equivalent));
      EXPECT_TRUE(equivalent->equals(first_sort));
      EXPECT_FALSE(first_sort->equals(wrong_domain));
      EXPECT_FALSE(first_sort->equals(wrong_range));
      EXPECT_TRUE(first_sort->is_relation());
      EXPECT_FALSE(wrong_range->is_relation());
    }

    TEST(SortEquality, UninterpretedDataSortsUseConstructorAndArguments) {
      Context context;
      Context other_context;
      auto item = std::make_shared<UninterpretedSort>("Item", std::vector<Sort>{}, context);
      auto equivalent = std::make_shared<UninterpretedSort>("Item", std::vector<Sort>{}, context);
      auto list = std::make_shared<UninterpretedSort>("List", std::vector<Sort>{item}, context);
      auto equivalent_list = std::make_shared<UninterpretedSort>("List", std::vector<Sort>{equivalent}, context);
      auto different_argument =
              std::make_shared<UninterpretedSort>("List", std::vector<Sort>{context.Int.sort()}, context);
      auto other_context_item = std::make_shared<UninterpretedSort>("Item", std::vector<Sort>{}, other_context);

      EXPECT_TRUE(item->equals(equivalent));
      EXPECT_TRUE(list->equals(equivalent_list));
      EXPECT_FALSE(list->equals(different_argument));
      EXPECT_FALSE(item->equals(other_context_item));
    }

    TEST(SortEquality, EnumerationsUseDeclarationIdentity) {
      Context context;
      Context other_context;
      auto color = context.enumeration("Color", {"red", "green"});
      auto other_color = other_context.enumeration("Color", {"red", "green"});

      EXPECT_TRUE(color.sort()->equals(color.sort()));
      EXPECT_FALSE(color.sort()->equals(other_color.sort()));
      EXPECT_TRUE(color.sort()->is_enum());
      EXPECT_FALSE(color.sort()->is_int());
    }

    TEST(SortEquality, SizedArraysUseTheirElementSort) {
      Context first;
      Context second;
      auto integers = first.SizedArray.sort(first.Int.sort());
      auto equivalent = second.SizedArray.sort(second.Int.sort());
      auto booleans = first.SizedArray.sort(first.Bool.sort());

      EXPECT_TRUE(integers->equals(equivalent));
      EXPECT_TRUE(equivalent->equals(integers));
      EXPECT_FALSE(integers->equals(booleans));
      EXPECT_FALSE(integers->equals(first.Array.sort(first.Int.sort(), first.Int.sort())));
    }

    TEST(SortEquality, NullAndDifferentCategoriesAreUnequal) {
      Context context;
      Sort null_sort;
      auto function_sort =
              std::make_shared<UFSort>(std::vector<Sort>{context.Int.sort()}, context.Bool.sort(), context);

      EXPECT_FALSE(context.Bool.sort()->equals(null_sort));
      EXPECT_FALSE(function_sort->equals(null_sort));
      EXPECT_FALSE(function_sort->equals(context.Bool.sort()));
    }

  } // namespace
} // namespace termface::core
