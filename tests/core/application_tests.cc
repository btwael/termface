// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(OperatorApplication, SortQueriesDoNotRevisitSharedSubexpressions) {
      class CountingConstant final: public Constant {
      public:
        CountingConstant(Context &context, std::size_t &requests)
            : Constant("x", context.Bool.sort(), context), _requests(requests) {}

        Sort sort() const override {
          ++_requests;
          return Constant::sort();
        }

      private:
        std::size_t &_requests;
      };

      Context context;
      std::size_t requests = 0;
      Expr expression = std::make_shared<CountingConstant>(context, requests);
      for(int i = 0; i < 40; ++i) {
        expression = context.And(expression, expression);
        EXPECT_TRUE(expression->sort()->is_bool());
        ASSERT_LE(requests, 8U);
      }
    }

    TEST(OperatorApplicationEquality, UsesOperatorIdentityAndStructuralOperands) {
      Context context;
      Expr x = context.Bool.constant("x");
      Expr y = context.Bool.constant("y");
      Expr first = context.And(x, y);
      Expr equivalent = context.And(context.Bool.constant("x"), context.Bool.constant("y"));
      Expr different_operand = context.And(x, x);

      EXPECT_TRUE(first->sy_equals(equivalent));
      EXPECT_TRUE(equivalent->sy_equals(first));
      EXPECT_FALSE(first->sy_equals(different_operand));
      EXPECT_TRUE(first->is_application());
      EXPECT_TRUE(std::dynamic_pointer_cast<AppExpr>(first)->is_op_app());
      EXPECT_TRUE(first->sort()->equals(context.Bool.sort()));
    }

    TEST(OperatorApplicationEquality, EquivalentApplicationsFromDifferentContextsAreUnequal) {
      Context first_context;
      Context second_context;
      Expr first = first_context.Not(first_context.Bool.constant("x"));
      Expr second = second_context.Not(second_context.Bool.constant("x"));

      EXPECT_FALSE(first->sy_equals(second));
    }

    TEST(UninterpretedFunctionApplication, EqualityAndResultSortAreStructural) {
      Context context;
      auto function_sort =
              std::make_shared<UFSort>(std::vector<Sort>{context.Int.sort()}, context.Bool.sort(), context);
      Expr function = context.constant("predicate", function_sort);
      Expr argument = context.constant("x", context.Int.sort());
      Expr first = context.apply(function, {argument});
      Expr equivalent =
              context.apply(context.constant("predicate", function_sort), {context.constant("x", context.Int.sort())});
      Expr different_argument = context.apply(function, {context.constant("y", context.Int.sort())});

      EXPECT_TRUE(first->sy_equals(equivalent));
      EXPECT_FALSE(first->sy_equals(different_argument));
      EXPECT_TRUE(std::dynamic_pointer_cast<AppExpr>(first)->is_uf_app());
      EXPECT_TRUE(first->sort()->equals(context.Bool.sort()));
    }

    TEST(UninterpretedFunctionApplication, EqualityRemainsContextSensitiveThroughTheFunction) {
      Context first_context;
      Context second_context;
      auto first_sort = std::make_shared<UFSort>(std::vector<Sort>{first_context.Int.sort()}, first_context.Bool.sort(),
                                                 first_context);
      auto second_sort = std::make_shared<UFSort>(std::vector<Sort>{second_context.Int.sort()},
                                                  second_context.Bool.sort(), second_context);
      Expr first = first_context.apply(first_context.constant("p", first_sort),
                                       {first_context.constant("x", first_context.Int.sort())});
      Expr second = second_context.apply(second_context.constant("p", second_sort),
                                         {second_context.constant("x", second_context.Int.sort())});

      EXPECT_FALSE(first->sy_equals(second));
    }

  } // namespace
} // namespace termface::core
