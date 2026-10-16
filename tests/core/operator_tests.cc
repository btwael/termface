// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(OperatorBuilder, RequiresDomainAndRangeRules) {
      Context context;

      EXPECT_THROW(OperatorBuilder(context).build("missing"), std::logic_error);
      EXPECT_THROW(OperatorBuilder(context).domain({context.Int.sort()}).build("missing-range"), std::logic_error);
      EXPECT_THROW(OperatorBuilder(context).range(context.Int.sort()).build("missing-domain"), std::logic_error);
    }

    TEST(OperatorBuilder, PreservesDeclaredAlgebraicProperties) {
      Context context;
      auto op = OperatorBuilder(context)
                        .domain({context.Int.sort(), context.Int.sort()})
                        .range(context.Int.sort())
                        .associativity(Associativity::both)
                        .commutative()
                        .idempotent()
                        .chainable()
                        .pairwise()
                        .left_neutral(context.Int.value("0"))
                        .right_neutral(context.Int.value("0"))
                        .absorbing(context.Int.value("1"))
                        .build("custom");

      EXPECT_TRUE(op->is_operator());
      EXPECT_FALSE(op->is_uninterpreted());
      EXPECT_EQ(op->associativity(), Associativity::both);
      EXPECT_TRUE(op->commutative());
      EXPECT_TRUE(op->idempotent());
      EXPECT_TRUE(op->chainable());
      EXPECT_TRUE(op->pairwise());
      EXPECT_FALSE(op->singleton_identity());
      ASSERT_TRUE(op->left_neutral().has_value());
      ASSERT_TRUE(op->right_neutral().has_value());
      ASSERT_TRUE(op->absorbing().has_value());
      EXPECT_TRUE((*op->left_neutral())->equals(context.Int.value("0")));
      EXPECT_TRUE(op->accepts({context.Int.sort(), context.Int.sort()}));
      EXPECT_FALSE(op->accepts({context.Int.sort()}));
      EXPECT_TRUE(op->range({context.Int.sort(), context.Int.sort()})->equals(context.Int.sort()));
    }

    TEST(OperatorBuilder, DefinesSingletonIdentityExplicitly) {
      Context context;
      auto op = OperatorBuilder(context)
                        .lambda_domain([sort = context.Int.sort()](const std::vector<Sort> &domain) {
                          return !domain.empty() &&
                                 std::all_of(domain.begin(), domain.end(),
                                             [&](const Sort &argument) { return sort->equals(argument); });
                        })
                        .range(context.Int.sort())
                        .associativity(Associativity::both)
                        .singleton_identity()
                        .build("custom");
      auto value = context.constant("value", context.Int.sort());

      EXPECT_TRUE(op->singleton_identity());
      EXPECT_TRUE(op->accepts({context.Int.sort()}));
      EXPECT_EQ(context.apply(*op, {value}), value);
      EXPECT_THROW(OperatorBuilder(context)
                           .domain({context.Int.sort()})
                           .range(context.Bool.sort())
                           .pairwise()
                           .singleton_identity()
                           .build("ambiguous"),
                   std::logic_error);
    }

    TEST(BuiltinOperators, EvaluateBooleanAndIntegerValues) {
      Context context;
      auto boolean_result = context.Bool.operators.And->evaluate(
              {context.Bool.value(true), context.Bool.value(false), context.Bool.value(true)});
      auto integer_result = context.Int.operators.add->evaluate(
              {context.Int.value("2"), context.Int.value("3"), context.Int.value("4")});
      auto comparison_result = context.Int.operators.lt->evaluate({context.Int.value("2"), context.Int.value("3")});

      ASSERT_TRUE(boolean_result.has_value());
      ASSERT_TRUE(integer_result.has_value());
      ASSERT_TRUE(comparison_result.has_value());
      EXPECT_TRUE((*boolean_result)->equals(context.Bool.value(false)));
      EXPECT_TRUE((*integer_result)->equals(context.Int.value("9")));
      EXPECT_TRUE((*comparison_result)->equals(context.Bool.value(true)));
      EXPECT_FALSE(context.Int.operators.add->evaluate({context.Bool.value(true)}).has_value());
    }

  } // namespace
} // namespace termface::core
