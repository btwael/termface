// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <stdexcept>

#include "termface/termface.hh"
#include "termface/z3.hh"

namespace termface::solvers::z3 {
  namespace {

    void expect_interpolant(core::Context &context, const core::Expr &a, const core::Expr &b,
                            const core::InterpolationResult &result) {
      ASSERT_EQ(result.result, core::CheckResult::unsat);
      ASSERT_NE(result.interpolant, nullptr);
      EXPECT_EQ(&result.interpolant->context(), &context);
      EXPECT_TRUE(result.interpolant->sort()->equals(context.Bool.sort()));

      Solver implication(context);
      implication.add({a, context.Not(result.interpolant)});
      EXPECT_EQ(implication.check(), core::CheckResult::unsat) << context.to_string(result.interpolant);

      Solver separation(context);
      separation.add({result.interpolant, b});
      EXPECT_EQ(separation.check(), core::CheckResult::unsat) << context.to_string(result.interpolant);

      auto symbols_a = context.free_variables(a);
      auto symbols_b = context.free_variables(b);
      for(const auto &symbol: context.free_variables(result.interpolant)) {
        auto matches = [&symbol](const auto &other) { return symbol->sy_equals(other); };
        EXPECT_TRUE(std::ranges::any_of(symbols_a, matches));
        EXPECT_TRUE(std::ranges::any_of(symbols_b, matches));
      }
    }

    TEST(Z3Interpolator, ImplementsCommonInterfaceAndEliminatesPrivateIntegerSymbols) {
      termface::Context context;
      std::unique_ptr<termface::Interpolator> interpolator = std::make_unique<termface::Z3Interpolator>(context);
      EXPECT_EQ(&interpolator->context(), &context);
      auto x = context.Int.constant("x");
      auto left = context.Int.constant("left");
      auto right = context.Int.constant("right");
      auto zero = context.Int.value("0")->expr();
      auto one = context.Int.value("1")->expr();
      auto a = context.And(context.eq(x, context.add(left, one)), context.ge(left, zero));
      auto b = context.And(context.eq(x, right), context.le(right, zero));

      expect_interpolant(context, a, b, interpolator->interpolate(a, b));
    }

    TEST(Z3Interpolator, PreservesArgumentOrderWithSeveralSharedSorts) {
      core::Context context;
      Interpolator interpolator(context);
      auto x = context.Int.constant("x");
      auto y = context.Int.constant("y");
      auto p = context.Bool.constant("p");
      auto local = context.Int.constant("local");
      auto zero = context.Int.value("0")->expr();
      auto one = context.Int.value("1")->expr();
      auto two = context.Int.value("2")->expr();
      auto a = context.And({context.eq(x, context.add(local, one)), p, context.ge(local, zero),
                            context.eq(y, context.add(x, two))});
      auto b = context.Or({context.le(y, two), context.le(x, zero), context.Not(p)});

      expect_interpolant(context, a, b, interpolator.interpolate(a, b));
    }

    TEST(Z3Interpolator, InterpolatesBooleanFormulas) {
      core::Context context;
      Interpolator interpolator(context);
      auto shared = context.Bool.constant("shared");
      auto left = context.Bool.constant("left");
      auto right = context.Bool.constant("right");
      auto a = context.And(context.Or(shared, left), context.Not(left));
      auto b = context.And(context.Not(shared), right);

      expect_interpolant(context, a, b, interpolator.interpolate(a, b));
    }

    TEST(Z3Interpolator, InterpolatesRealArithmetic) {
      core::Context context;
      Interpolator interpolator(context);
      auto x = context.Real.constant("x");
      auto local = context.Real.constant("local");
      auto half = context.Real.value("1/2")->expr();
      auto a = context.And(context.gt(x, local), context.eq(local, half));
      auto b = context.le(x, half);

      expect_interpolant(context, a, b, interpolator.interpolate(a, b));
    }

    TEST(Z3Interpolator, InterpolatesBitVectors) {
      core::Context context;
      Interpolator interpolator(context);
      auto x = context.BitVec.constant("x", 8);
      auto local = context.BitVec.constant("local", 8);
      auto bound = context.BitVec.value("16", 8)->expr();
      auto a = context.And(context.eq(x, local), context.BitVec.apply("bvuge", {local, bound}));
      auto b = context.BitVec.apply("bvult", {x, bound});

      expect_interpolant(context, a, b, interpolator.interpolate(a, b));
    }

    TEST(Z3Interpolator, InterpolatesArrayReads) {
      core::Context context;
      Interpolator interpolator(context);
      auto array = context.Array.constant("a", context.Int.sort(), context.Int.sort());
      auto local = context.Int.constant("local");
      auto zero = context.Int.value("0")->expr();
      auto one = context.Int.value("1")->expr();
      auto a = context.And(context.eq(context.select(array, zero), local), context.eq(local, one));
      auto b = context.eq(context.select(array, zero), zero);

      expect_interpolant(context, a, b, interpolator.interpolate(a, b));
    }

    TEST(Z3Interpolator, HandlesFalseAndTruePartitionsWithoutSharedSymbols) {
      core::Context context;
      Interpolator interpolator(context);
      auto yes = context.Bool.True();
      auto no = context.Bool.False();

      expect_interpolant(context, no, yes, interpolator.interpolate(no, yes));
      expect_interpolant(context, yes, no, interpolator.interpolate(yes, no));
      expect_interpolant(context, no, no, interpolator.interpolate(no, no));
      auto result = interpolator.interpolate(yes, yes);
      EXPECT_EQ(result.result, core::CheckResult::sat);
      EXPECT_EQ(result.interpolant, nullptr);
    }

    TEST(Z3Interpolator, ReturnsCanonicalInterpolantsForFalsePartitions) {
      core::Context context;
      Interpolator interpolator(context);
      auto p = context.Bool.constant("p");
      auto no = context.Bool.False();

      auto false_a = interpolator.interpolate(no, p);
      expect_interpolant(context, no, p, false_a);
      EXPECT_EQ(false_a.interpolant, context.Bool.False());

      auto false_b = interpolator.interpolate(p, no);
      expect_interpolant(context, p, no, false_b);
      EXPECT_EQ(false_b.interpolant, context.Bool.True());

      // Either constant is valid when both partitions are false; prefer the B=false rule.
      auto both_false = interpolator.interpolate(no, no);
      expect_interpolant(context, no, no, both_false);
      EXPECT_EQ(both_false.interpolant, context.Bool.True());
    }

    TEST(Z3Interpolator, HandlesFalsePartitionsWithOtherwiseUnsupportedInputs) {
      core::Context context;
      Interpolator interpolator(context);
      auto x = context.Int.constant("x");
      auto quantified = context.forall({x}, context.eq(x, x));
      auto function = context.UF.constant("f", {context.Int.sort()}, context.Int.sort());
      auto application = context.eq(context.apply(function, {x}), x);
      auto no = context.Bool.False();

      for(const auto &formula: {quantified, application}) {
        auto false_a = interpolator.interpolate(no, formula);
        expect_interpolant(context, no, formula, false_a);
        EXPECT_EQ(false_a.interpolant, context.Bool.False());

        auto false_b = interpolator.interpolate(formula, no);
        expect_interpolant(context, formula, no, false_b);
        EXPECT_EQ(false_b.interpolant, context.Bool.True());
      }
      EXPECT_THROW(interpolator.interpolate(no, nullptr), std::invalid_argument);
      EXPECT_THROW(interpolator.interpolate(nullptr, no), std::invalid_argument);
      core::Context foreign;
      EXPECT_THROW(interpolator.interpolate(no, foreign.Bool.True()), std::invalid_argument);
      EXPECT_THROW(interpolator.interpolate(foreign.Bool.True(), no), std::invalid_argument);
    }

    TEST(Z3Interpolator, HandlesContradictoryPartitionsWithDisjointSymbols) {
      core::Context context;
      Interpolator interpolator(context);
      auto x = context.Int.constant("x");
      auto y = context.Int.constant("y");
      auto zero = context.Int.value("0")->expr();
      auto contradiction = context.And(context.gt(x, zero), context.lt(x, zero));
      auto other = context.gt(y, zero);

      expect_interpolant(context, contradiction, other, interpolator.interpolate(contradiction, other));
      expect_interpolant(context, other, contradiction, interpolator.interpolate(other, contradiction));
    }

    TEST(Z3Interpolator, HandlesTautologicalOccurrencesOfSharedSymbols) {
      core::Context context;
      Interpolator interpolator(context);
      auto x = context.Bool.constant("x");
      auto tautology = context.eq(x, x);
      auto contradiction = context.And(x, context.Not(x));

      expect_interpolant(context, tautology, contradiction, interpolator.interpolate(tautology, contradiction));
      expect_interpolant(context, contradiction, tautology, interpolator.interpolate(contradiction, tautology));
    }

    TEST(Z3Interpolator, RecognizesSyntacticallyEqualSymbolDeclarations) {
      core::Context context;
      Interpolator interpolator(context);
      auto first = context.Int.constant("x");
      auto second = context.Int.constant("x");
      ASSERT_NE(first.get(), second.get());
      auto zero = context.Int.value("0")->expr();
      auto a = context.gt(first, zero);
      auto b = context.le(second, zero);

      expect_interpolant(context, a, b, interpolator.interpolate(a, b));
    }

    TEST(Z3Interpolator, SeparatesSameNamesWithDifferentSorts) {
      core::Context context;
      Interpolator interpolator(context);
      auto integer = context.Int.constant("x");
      auto boolean = context.Bool.constant("x");
      auto result = interpolator.interpolate(context.gt(integer, context.Int.value("0")->expr()), boolean);

      EXPECT_EQ(result.result, core::CheckResult::sat);
      EXPECT_EQ(result.interpolant, nullptr);
    }

    TEST(Z3Interpolator, KeepsCallsIndependentAfterUnsatSatAndUnknownResults) {
      core::Context context;
      Interpolator interpolator(context);
      auto p = context.Bool.constant("termface.interpolant");
      auto q = context.Bool.constant("termface.interpolation.error");
      auto a = context.And(p, q);
      auto b = context.Or(context.Not(p), context.Not(q));

      expect_interpolant(context, a, b, interpolator.interpolate(a, b));
      auto sat = interpolator.interpolate(a, a);
      EXPECT_EQ(sat.result, core::CheckResult::sat);
      EXPECT_EQ(sat.interpolant, nullptr);
      auto unsupported = interpolator.interpolate(context.forall({p}, p), b);
      EXPECT_EQ(unsupported.result, core::CheckResult::unknown);
      EXPECT_EQ(unsupported.interpolant, nullptr);
      expect_interpolant(context, b, a, interpolator.interpolate(b, a));
    }

    TEST(Z3Interpolator, ReportsUnsupportedUninterpretedFunctions) {
      core::Context context;
      Interpolator interpolator(context);
      auto function = context.UF.constant("f", {context.Int.sort()}, context.Int.sort());
      auto x = context.Int.constant("x");
      auto a = context.eq(context.apply(function, {x}), x);
      auto result = interpolator.interpolate(a, context.Not(a));

      EXPECT_EQ(result.result, core::CheckResult::unknown);
      EXPECT_EQ(result.interpolant, nullptr);
    }

    TEST(Z3Interpolator, RejectsNullNonBooleanAndForeignInputs) {
      core::Context context;
      core::Context foreign;
      Interpolator interpolator(context);
      auto yes = context.Bool.True();
      auto integer = context.Int.constant("x");

      EXPECT_THROW(interpolator.interpolate(nullptr, yes), std::invalid_argument);
      EXPECT_THROW(interpolator.interpolate(yes, nullptr), std::invalid_argument);
      EXPECT_THROW(interpolator.interpolate(integer, yes), std::invalid_argument);
      EXPECT_THROW(interpolator.interpolate(yes, integer), std::invalid_argument);
      EXPECT_THROW(interpolator.interpolate(foreign.Bool.True(), yes), std::invalid_argument);
      EXPECT_THROW(interpolator.interpolate(yes, foreign.Bool.True()), std::invalid_argument);

      auto mixed = std::make_shared<core::OpAppExpr>(context.Bool.operators.Not.get(),
                                                     std::vector<core::Expr>{foreign.Bool.True()}, context);
      EXPECT_THROW(interpolator.interpolate(mixed, yes), std::invalid_argument);
    }

  } // namespace
} // namespace termface::solvers::z3
