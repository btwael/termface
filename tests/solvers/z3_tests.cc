// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "termface/core/context.hh"
#include "termface/solvers/z3/solver.hh"
#include "../../src/solvers/z3/expr_encoder.hh"
#include "../../src/solvers/z3/model_decoder.hh"

namespace termface::solvers::z3 {
  namespace {

    core::Expr integer(core::Context &context, std::string value) {
      return std::make_shared<core::Literal>(context.Int.value(std::move(value)), context);
    }

    TEST(Z3Solver, SolvesRealAndMixedArithmetic) {
      core::Context context;
      auto x = context.Real.constant("x");
      auto half = context.Real.value("1/2")->expr();
      auto one = context.Int.value("1")->expr();
      Solver solver(context);
      solver.add(context.eq(x, context.div(context.to_real(one), context.Real.value("2")->expr())));

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      EXPECT_TRUE(solver.model()->value(x)->equals(context.Real.value("0.5")));
      EXPECT_TRUE(solver.model()->eval(context.is_int(x))->equals(context.Bool.value(false)));
      EXPECT_TRUE(solver.model()->eval(context.to_int(context.neg(x)))->equals(context.Int.value("-1")));

      Solver contradiction(context);
      contradiction.add(context.Not(context.eq(x, half)));
      contradiction.add(context.eq(x, context.Real.value("0.5")->expr()));
      EXPECT_EQ(contradiction.check(), core::CheckResult::unsat);

      Solver division_by_zero(context);
      division_by_zero.add(
              context.eq(context.div(half, context.Real.value("0")->expr()), context.Real.value("42")->expr()));
      EXPECT_EQ(division_by_zero.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, EliminatesRealQuantifiers) {
      core::Context context;
      auto x = context.Real.constant("x");
      auto y = context.Real.constant("y");
      auto half = context.Real.value("1/2")->expr();
      Solver solver(context);
      auto eliminated = solver.qe(context.exists({x}, context.And(context.eq(x, half), context.lt(y, x))));
      solver.add(context.Not(context.eq(eliminated, context.lt(y, half))));
      EXPECT_EQ(solver.check(), core::CheckResult::unsat);
    }

    bool contains(const std::vector<core::Expr> &expressions, const core::Expr &target) {
      return std::ranges::find(expressions, target) != expressions.end();
    }

    TEST(Z3Solver, BitVectorEvaluationMatchesZ3) {
      core::Context context;
      auto x = context.BitVec.hexadecimal("fb")->expr();
      auto y = context.BitVec.value("3", 8)->expr();
      const std::vector<std::string> unary = {"bvnot",      "bvredor",    "bvredand", "bvneg",
                                              "ubv_to_int", "sbv_to_int", "bvnego"};
      const std::vector<std::string> binary = {
              "bvand",   "bvor",    "bvxor",   "bvnand",  "bvnor",   "bvxnor",  "bvcomp", "bvadd",  "bvsub",
              "bvmul",   "bvudiv",  "bvurem",  "bvsdiv",  "bvsrem",  "bvsmod",  "bvshl",  "bvlshr", "bvashr",
              "bvult",   "bvule",   "bvugt",   "bvuge",   "bvslt",   "bvsle",   "bvsgt",  "bvsge",  "bvuaddo",
              "bvsaddo", "bvumulo", "bvsmulo", "bvusubo", "bvssubo", "bvsdivo", "concat"};

      auto verify = [&](const core::Expr &term) {
        auto folded = context.eval(term);
        ASSERT_TRUE(folded->is_literal()) << context.to_string(term);
        Solver solver(context);
        solver.add(context.Not(context.eq(term, folded)));
        EXPECT_EQ(solver.check(), core::CheckResult::unsat) << context.to_string(term);
      };
      for(const auto &name: unary) { verify(context.BitVec.apply(name, {x})); }
      for(const auto &name: binary) { verify(context.BitVec.apply(name, {x, y})); }
      verify(context.BitVec.extract(5, 2, x));
      verify(context.BitVec.apply("repeat", {3}, {x}));
      verify(context.BitVec.apply("zero_extend", {4}, {x}));
      verify(context.BitVec.apply("sign_extend", {4}, {x}));
      verify(context.BitVec.apply("rotate_left", {3}, {x}));
      verify(context.BitVec.apply("rotate_right", {3}, {x}));
      verify(context.BitVec.int_to_bv(8, context.Int.value("-5")->expr()));
      verify(context.BitVec.apply("bvuaddo", {context.BitVec.value("255", 8)->expr(), y}));
      verify(context.BitVec.apply("bvsaddo", {context.BitVec.value("127", 8)->expr(), y}));
      verify(context.BitVec.apply("bvsdivo",
                                  {context.BitVec.value("128", 8)->expr(), context.BitVec.value("255", 8)->expr()}));
    }

    TEST(Z3Solver, SolvesRecursiveDatatypesAndDecodesValues) {
      core::Context context;
      auto definitions = context.datatypes();
      auto list = definitions.declare("IntList");
      list.add_constructor("nil");
      list.add_constructor("cons", {{"head", context.Int.sort()}, {"tail", list.ref()}});
      auto datatype = definitions.build().at("IntList");
      auto xs = datatype.constant("xs");
      auto nil = datatype.make("nil");
      auto value = datatype.make("cons", {context.Int.value("7")->expr(), nil});
      Solver solver(context);
      solver.add(context.eq(xs, value));

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      EXPECT_TRUE(solver.model()->value(xs)->equals(std::dynamic_pointer_cast<core::Literal>(value)->value()));
      EXPECT_TRUE(solver.model()->eval(datatype.is("cons", xs))->equals(context.Bool.value(true)));
      EXPECT_TRUE(solver.model()->eval(datatype.select("head", xs))->equals(context.Int.value("7")));

      Solver disjoint(context);
      disjoint.add(context.eq(datatype.make("nil"), datatype.make("cons", {context.Int.value("0")->expr(), nil})));
      EXPECT_EQ(disjoint.check(), core::CheckResult::unsat);

      Solver unspecified_selector(context);
      unspecified_selector.add(context.eq(datatype.select("head", nil), context.Int.value("42")->expr()));
      EXPECT_EQ(unspecified_selector.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, SolvesMutuallyRecursiveDatatypes) {
      core::Context context;
      auto definitions = context.datatypes();
      auto tree = definitions.declare("Tree");
      auto forest = definitions.declare("Forest");
      tree.add_constructor("leaf", {{"value", context.Int.sort()}});
      tree.add_constructor("node", {{"children", forest.ref()}});
      forest.add_constructor("empty");
      forest.add_constructor("cons", {{"head", tree.ref()}, {"tail", forest.ref()}});
      auto types = definitions.build();
      auto root = types.at("Tree").constant("root");
      auto leaf = types.at("Tree").make("leaf", {context.Int.value("4")->expr()});
      auto children = types.at("Forest").make("cons", {leaf, types.at("Forest").make("empty")});
      Solver solver(context);
      solver.add(context.eq(root, types.at("Tree").make("node", {children})));

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto value = solver.model()->value(root);
      EXPECT_EQ(value->to_string(), "(node (cons (leaf 4) empty))");
    }

    TEST(Z3Solver, DecodesLargeBitVectorModelValues) {
      core::Context context;
      Solver solver(context);
      auto x = context.BitVec.constant("x", 256);
      auto all_ones = context.BitVec.binary(std::string(256, '1'))->expr();
      solver.add(context.eq(x, all_ones));
      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto value = std::dynamic_pointer_cast<core::BitVecValue>(solver.model()->value(x));
      ASSERT_TRUE(value);
      EXPECT_EQ(value->bits(), std::string(256, '1'));
      auto universe = solver.model()->universe(x->sort());
      EXPECT_TRUE(universe->is_finite());
      EXPECT_FALSE(universe->size());
      EXPECT_FALSE(universe->values());
    }

    TEST(Z3Solver, EnumeratesSmallBitVectorUniverses) {
      core::Context context;
      Solver solver(context);
      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto universe = solver.model()->universe(context.BitVec.sort(2));
      ASSERT_EQ(universe->size(), 4);
      auto values = universe->values();
      ASSERT_TRUE(values);
      EXPECT_EQ(values->size(), 4);
      EXPECT_EQ(context.to_string(values->at(3)->expr()), "#b11");
    }

    TEST(Z3Solver, SolvesAndEvaluatesBooleanAndIntegerExpressions) {
      core::Context context;
      Solver solver(context);
      auto x = context.constant("x", context.Int.sort());
      auto enabled = context.Bool.constant("enabled");

      solver.add({enabled, context.gt(x, integer(context, "10")), context.lt(x, integer(context, "20"))});

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto model = solver.model();
      auto value = std::dynamic_pointer_cast<core::IntValue>(model->value(x));

      ASSERT_TRUE(value);
      auto native_value = std::stoll(value->value());
      EXPECT_GT(native_value, 10);
      EXPECT_LT(native_value, 20);
      EXPECT_TRUE(model->defines(x));
      auto enabled_value = std::dynamic_pointer_cast<core::BoolValue>(model->value(enabled));
      ASSERT_TRUE(enabled_value);
      EXPECT_TRUE(enabled_value->value());
    }

    TEST(Z3Solver, DetectsUnsatisfiableIntegerConstraints) {
      core::Context context;
      Solver solver(context);
      auto x = context.constant("x", context.Int.sort());
      auto zero = integer(context, "0");

      solver.add({context.lt(x, zero), context.ge(x, zero)});

      EXPECT_EQ(solver.check(), core::CheckResult::unsat);
    }

    TEST(Z3Solver, DisablesUnsatCoresByDefault) {
      core::Context context;
      Solver solver(context);

      solver.add(context.Bool.False());

      ASSERT_EQ(solver.check(), core::CheckResult::unsat);
      EXPECT_THROW(solver.unsat_core(), std::logic_error);
    }

    TEST(Z3Solver, ReturnsUnsatCoreOfAssertions) {
      core::Context context;
      Solver solver(context, true);
      auto value = context.Bool.constant("value");
      auto not_value = context.Not(value);
      auto irrelevant = context.Bool.constant("irrelevant");

      EXPECT_THROW(solver.unsat_core(), std::logic_error);
      solver.add({value, not_value, irrelevant});

      ASSERT_EQ(solver.check(), core::CheckResult::unsat);
      auto core = solver.unsat_core();

      ASSERT_EQ(core.size(), 2);
      EXPECT_TRUE(contains(core, value));
      EXPECT_TRUE(contains(core, not_value));
      EXPECT_FALSE(contains(core, irrelevant));
    }

    TEST(Z3Solver, ReturnsAssertionsAndAssumptionsInUnsatCore) {
      core::Context context;
      Solver solver(context, true);
      auto value = context.Bool.constant("value");
      auto not_value = context.Not(value);
      auto irrelevant = context.Bool.constant("irrelevant");

      solver.add(value);

      ASSERT_EQ(solver.check({not_value, irrelevant}), core::CheckResult::unsat);
      auto core = solver.unsat_core();

      ASSERT_EQ(core.size(), 2);
      EXPECT_TRUE(contains(core, value));
      EXPECT_TRUE(contains(core, not_value));
      EXPECT_FALSE(contains(core, irrelevant));
    }

    TEST(Z3Solver, InvalidatesUnsatCoreWhenSolverStateChanges) {
      core::Context context;
      Solver solver(context, true);
      auto value = context.Bool.constant("value");
      auto not_value = context.Not(value);

      solver.add(value);
      solver.push();
      solver.add(not_value);
      ASSERT_EQ(solver.check(), core::CheckResult::unsat);
      EXPECT_NO_THROW(solver.unsat_core());

      solver.pop();
      EXPECT_THROW(solver.unsat_core(), std::logic_error);
      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      EXPECT_THROW(solver.unsat_core(), std::logic_error);

      solver.reset();
      EXPECT_THROW(solver.unsat_core(), std::logic_error);
      EXPECT_EQ(solver.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, ReturnsUnsatCoreFromClone) {
      core::Context context;
      Solver solver(context, true);
      auto value = context.Bool.constant("value");
      auto not_value = context.Not(value);

      solver.add(value);
      solver.push();
      solver.add(not_value);

      auto clone = solver.clone();
      ASSERT_EQ(clone->check(), core::CheckResult::unsat);
      auto core = clone->unsat_core();

      ASSERT_EQ(core.size(), 2);
      EXPECT_TRUE(contains(core, value));
      EXPECT_TRUE(contains(core, not_value));

      clone->pop();
      EXPECT_EQ(clone->check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, ValidatesAssumptions) {
      core::Context context;
      Solver solver(context);

      EXPECT_THROW(solver.check({core::Expr{}}), std::invalid_argument);
      EXPECT_THROW(solver.check({integer(context, "1")}), std::invalid_argument);
    }

    TEST(Z3Solver, SimplifiedNestedEqualityPreservesSatisfiability) {
      core::Context context;
      auto left = context.Bool.constant("left");
      auto middle = context.Bool.constant("middle");
      auto right = context.Bool.constant("right");
      auto expression = context.eq(left, context.eq(middle, right));
      auto simplified = context.simplify(expression);

      Solver original_solver(context);
      original_solver.add({context.Not(left), middle, context.Not(right), expression});
      EXPECT_EQ(original_solver.check(), core::CheckResult::sat);

      Solver simplified_solver(context);
      simplified_solver.add({context.Not(left), middle, context.Not(right), simplified});
      EXPECT_EQ(simplified_solver.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, SimplifiesBooleanEqualityToIntegerComparisonWithoutChangingItsSorts) {
      core::Context context;
      auto condition = context.Bool.constant("condition");
      auto value = context.Int.constant("value");
      auto zero = integer(context, "0");
      auto expression = context.eq(condition, context.eq(value, zero));
      auto simplified = context.simplify(expression);

      Solver original_solver(context);
      original_solver.add({condition, context.eq(value, zero), expression});
      EXPECT_EQ(original_solver.check(), core::CheckResult::sat);

      Solver simplified_solver(context);
      simplified_solver.add({condition, context.eq(value, zero), simplified});
      EXPECT_EQ(simplified_solver.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, SimplifiedNestedDistinctPreservesSatisfiability) {
      core::Context context;
      auto left = context.Bool.constant("left");
      auto middle = context.Bool.constant("middle");
      auto right = context.Bool.constant("right");
      auto expression = context.distinct(left, context.distinct(middle, right));
      auto simplified = context.simplify(expression);

      Solver solver(context);
      solver.add({context.Not(left), middle, context.Not(right), simplified});

      EXPECT_EQ(solver.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, EncodesEveryBooleanAndIntegerOperator) {
      core::Context context;
      Solver solver(context);
      auto minus_two = integer(context, "-2");
      auto one = integer(context, "1");
      auto two = integer(context, "2");
      auto three = integer(context, "3");
      auto five = integer(context, "5");
      auto six = integer(context, "6");

      solver.add({context.Not(context.Bool.False()), context.And({context.Bool.True(), context.Bool.True()}),
                  context.Or({context.Bool.False(), context.Bool.True()}),
                  context.Xor({context.Bool.True(), context.Bool.False()}),
                  context.implies(context.Bool.False(), context.Bool.False()),
                  context.eq(context.ite(context.Bool.True(), one, two), one), context.distinct(one, two),
                  context.eq(context.add(one, two), three), context.eq(context.sub(three, one), two),
                  context.eq(context.mul({two, three}), six), context.eq(context.div(five, two), two),
                  context.eq(context.mod(five, two), one), context.eq(context.abs(minus_two), two),
                  context.eq(context.neg(two), minus_two), context.lt(one, two), context.le(two, two),
                  context.gt(two, one), context.ge(two, two)});

      EXPECT_EQ(solver.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, EncodesQuantifiersAndUninterpretedFunctionApplications) {
      core::Context context;
      Solver solver(context);
      auto x = context.constant("x", context.Int.sort());
      auto shadowed_x = context.constant("x", context.Int.sort());
      auto function_sort =
              std::make_shared<core::UFSort>(std::vector<core::Sort>{context.Int.sort()}, context.Bool.sort(), context);
      auto predicate = context.constant("p", function_sort);

      solver.add({context.forall({x}, context.eq(context.apply(predicate, {x}), context.apply(predicate, {x}))),
                  context.forall({x}, context.exists({shadowed_x}, context.gt(shadowed_x, x)))});

      EXPECT_EQ(solver.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, EliminatesExistentialIntegerQuantifiers) {
      core::Context context;
      Solver solver(context);
      auto x = context.Int.constant("x");
      auto y = context.Int.constant("y");
      auto zero = integer(context, "0");
      auto two = integer(context, "2");
      auto formula = context.exists({x}, context.And(context.ge(x, zero), context.eq(y, context.mul(two, x))));

      auto eliminated = solver.qe(formula);

      EXPECT_TRUE(eliminated->sort()->equals(context.Bool.sort()));
      auto free_variables = context.free_variables(eliminated);
      EXPECT_TRUE(contains(free_variables, y));
      EXPECT_FALSE(contains(free_variables, x));

      Solver equivalence(context);
      equivalence.add(context.distinct(formula, eliminated));
      EXPECT_EQ(equivalence.check(), core::CheckResult::unsat);
    }

    TEST(Z3Solver, QuantifierEliminationPreservesFreeBooleanAndIntegerConditions) {
      core::Context context;
      auto a = context.Bool.constant("a");
      auto b = context.Bool.constant("b");
      auto x = context.Int.constant("x");
      std::vector<core::Expr> conditions{a, context.Not(a), context.eq(x, integer(context, "7"))};
      Solver solver(context);
      for(const auto &condition: conditions) {
        auto formula = context.exists({b}, context.And(condition, b));
        auto eliminated = solver.qe(formula);
        // Equivalence is checked for every value of the free inputs. Merely
        // preserving satisfiability would incorrectly permit returning true.
        Solver equivalence(context);
        equivalence.add(context.distinct(eliminated, condition));
        EXPECT_EQ(equivalence.check(), core::CheckResult::unsat);
      }
    }

    TEST(Z3Solver, ExactProjectionCanBeNegatedToEliminateUniversalQuantifiers) {
      core::Context context;
      auto a = context.Bool.constant("a");
      auto b = context.Bool.constant("b");
      Solver solver(context);
      auto negated = solver.qe(context.exists({b}, context.Not(context.Or(a, b))));
      auto eliminated = context.Not(negated);
      Solver equivalence(context);
      equivalence.add(context.distinct(eliminated, a));
      EXPECT_EQ(equivalence.check(), core::CheckResult::unsat);
    }

    TEST(Z3Solver, EliminatesExistentialBitVectorQuantifiers) {
      core::Context context;
      Solver solver(context);
      auto x = context.BitVec.constant("x", 8);
      auto y = context.BitVec.constant("y", 8);
      auto five = context.BitVec.value("5", 8)->expr();
      auto formula =
              context.exists({x}, context.And(context.BitVec.ult(x, five), context.eq(y, context.BitVec.add(x, five))));

      auto eliminated = solver.qe(formula);
      EXPECT_FALSE(contains(context.free_variables(eliminated), x));

      Solver equivalence(context);
      equivalence.add(context.distinct(formula, eliminated));
      EXPECT_EQ(equivalence.check(), core::CheckResult::unsat);
    }

    TEST(Z3Solver, PreservesFreeFunctionApplicationsDuringQuantifierElimination) {
      core::Context context;
      Solver solver(context);
      auto x = context.Int.constant("x");
      auto y = context.Int.constant("y");
      auto predicate = context.UF.constant("predicate", {context.Int.sort()}, context.Bool.sort());
      auto application = context.apply(predicate, {y});
      auto formula = context.exists({x}, context.And(context.eq(x, integer(context, "0")), application));

      auto eliminated = solver.qe(formula);

      Solver equivalence(context);
      equivalence.add(context.distinct(formula, eliminated));
      EXPECT_EQ(equivalence.check(), core::CheckResult::unsat);
      EXPECT_TRUE(contains(context.free_variables(eliminated), predicate));
    }

    TEST(Z3Solver, QuantifierEliminationValidatesItsInput) {
      core::Context context;
      Solver solver(context);
      auto x = context.Int.constant("x");

      EXPECT_THROW(solver.qe({}), std::invalid_argument);
      EXPECT_THROW(solver.qe(context.Bool.True()), std::invalid_argument);
      EXPECT_THROW(solver.qe(context.forall({x}, context.eq(x, x))), std::invalid_argument);
    }

    TEST(Z3Solver, QuantifierEliminationDoesNotChangeSolverState) {
      core::Context context;
      Solver solver(context);
      auto x = context.Int.constant("x");
      auto y = context.Int.constant("y");
      solver.add(context.eq(y, integer(context, "7")));
      ASSERT_EQ(solver.check(), core::CheckResult::sat);

      auto eliminated = solver.qe(context.exists({x}, context.eq(x, integer(context, "0"))));

      EXPECT_TRUE(eliminated->sy_equals(context.Bool.True()));
      EXPECT_TRUE(solver.model()->value(y)->equals(context.Int.value("7")));
    }

    TEST(Z3Solver, TimeoutSettingSupportsQEChecksResetAndClone) {
      core::Context context;
      Solver solver(context);
      core::Solver &base = solver;
      base.set_timeout(1000);
      auto x = context.Int.constant("x");
      auto y = context.Int.constant("y");
      auto formula = context.exists({x}, context.And(context.ge(x, integer(context, "0")),
                                                     context.eq(y, context.mul(integer(context, "2"), x))));
      auto eliminated = solver.qe(formula);
      solver.add(context.distinct(formula, eliminated));
      EXPECT_EQ(solver.check(), core::CheckResult::unsat);
      auto copy = solver.clone();
      EXPECT_EQ(copy->check(), core::CheckResult::unsat);
      copy->reset();
      copy->set_timeout(0);
      EXPECT_EQ(copy->check(), core::CheckResult::sat);
      solver.reset();
      EXPECT_EQ(solver.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, BoundsQuantifierEliminationWithTimeout) {
      core::Context context;
      Solver solver(context);
      solver.set_timeout(1);
      std::vector<core::Expr> variables;
      std::vector<core::Expr> bounds;
      std::vector<core::Expr> summands;
      for(int i = 0; i < 40; ++i) {
        auto x = context.fresh_constant("x", context.Int.sort());
        variables.push_back(x);
        bounds.push_back(context.And(context.ge(x, integer(context, "0")), context.le(x, integer(context, "1"))));
        summands.push_back(context.mul(integer(context, std::to_string(2 * i + 3)), x));
      }
      auto y = context.Int.constant("y");
      bounds.push_back(context.eq(y, context.add(summands)));
      auto formula = context.exists(variables, context.And(bounds));
      // Z3 may report cancellation directly or return residual quantifiers that
      // the decoder rejects. Neither path provides a completed QE result.
      EXPECT_THROW(solver.qe(formula), std::exception);
      // Cancellation of a tactic must not poison subsequent solver operations.
      solver.set_timeout(1000);
      solver.add(context.eq(y, integer(context, "7")));
      EXPECT_EQ(solver.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, TimeoutAppliesToChecksAndSurvivesCloneAndReset) {
      core::Context context;
      Solver solver(context);
      solver.set_timeout(1);
      // Eleven pigeons cannot occupy ten holes. The Boolean search is large
      // enough to exceed 1 ms, while encoding the constraints remains cheap.
      std::vector<std::vector<core::Expr>> pigeons(11);
      std::vector<core::Expr> constraints;
      for(auto &pigeon: pigeons) {
        for(int hole = 0; hole < 10; ++hole) { pigeon.push_back(context.fresh_constant("p", context.Bool.sort())); }
        constraints.push_back(context.Or(pigeon));
      }
      for(int hole = 0; hole < 10; ++hole) {
        for(std::size_t i = 0; i < pigeons.size(); ++i) {
          for(std::size_t j = 0; j < i; ++j) {
            constraints.push_back(context.Not(context.And(pigeons[i][hole], pigeons[j][hole])));
          }
        }
      }
      solver.add(constraints);
      EXPECT_EQ(solver.check(), core::CheckResult::unknown);
      auto copy = solver.clone();
      EXPECT_EQ(copy->check(), core::CheckResult::unknown);
      solver.reset();
      solver.add(constraints);
      EXPECT_EQ(solver.check({context.Bool.True()}), core::CheckResult::unknown);
    }

    TEST(Z3Solver, EncodesArrayOperations) {
      core::Context context;
      Solver solver(context);
      auto zero = integer(context, "0");
      auto two = integer(context, "2");
      auto ten = integer(context, "10");
      auto constant = context.Array.constant(context.Int.sort(), zero);
      auto stored = context.store(constant, two, ten);

      solver.add({context.eq(context.select(stored, two), ten),
                  context.eq(context.select(stored, integer(context, "3")), zero)});

      EXPECT_EQ(solver.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, EncodesSizedArrayOperationsAndNonnegativeSizes) {
      core::Context context;
      auto array = context.SizedArray.constant("array", context.Int.sort());
      auto size = context.SizedArray.size(array);
      auto zero = integer(context, "0");
      auto two = integer(context, "2");
      auto ten = integer(context, "10");
      auto twenty = integer(context, "20");
      auto fallback = integer(context, "99");

      Solver negative_size(context);
      negative_size.add(context.lt(size, zero));
      EXPECT_EQ(negative_size.check(), core::CheckResult::unsat);

      Solver operations(context);
      operations.add({context.eq(size, two), context.eq(context.SizedArray.select(array, zero, fallback), ten),
                      context.eq(context.SizedArray.select(array, integer(context, "1"), fallback), twenty),
                      context.eq(context.SizedArray.select(array, integer(context, "-1"), fallback), fallback),
                      context.eq(context.SizedArray.select(array, two, fallback), fallback)});
      EXPECT_EQ(operations.check(), core::CheckResult::sat);

      auto in_bounds = context.SizedArray.store(array, integer(context, "1"), ten);
      operations.add(context.eq(context.SizedArray.select(in_bounds, integer(context, "1"), fallback), ten));
      EXPECT_EQ(operations.check(), core::CheckResult::sat);

      Solver out_of_bounds(context);
      out_of_bounds.add({context.eq(size, two), context.distinct(context.SizedArray.store(array, two, ten), array)});
      EXPECT_EQ(out_of_bounds.check(), core::CheckResult::unsat);
    }

    TEST(Z3Solver, ClipsSizedArrayAggregatesAndCountsOnlyValidCells) {
      core::Context context;
      const auto &arrays = context.SizedArray;
      auto number = [&](int n) { return integer(context, std::to_string(n)); };
      auto empty = arrays.value(context.Int.sort(), {})->expr();
      auto a = arrays.value(context.Int.sort(), {context.Int.value("-2"), context.Int.value("0"),
                                                 context.Int.value("5"), context.Int.value("-2")})
                       ->expr();
      auto expected =
              context.And({context.eq(arrays.sum(a, number(-3), number(9)), number(1)),
                           context.eq(arrays.sum(a, number(1), number(3)), number(5)),
                           context.eq(arrays.sum(a, number(3), number(1)), number(0)),
                           context.eq(arrays.count(a, number(-3), number(9), number(0)), number(1)),
                           context.eq(arrays.count(a, number(0), number(4), integer(context, "(- 2)")), number(2)),
                           context.eq(arrays.count(a, number(0), number(3), number(-2)), number(1)),
                           context.eq(arrays.count(a, number(3), number(1), number(0)), number(0)),
                           context.eq(arrays.count(empty, number(-3), number(9), number(0)), number(0)),
                           context.eq(arrays.sum(empty, number(-3), number(9)), number(0))});
      Solver solver(context);
      solver.add(context.Not(expected));
      EXPECT_EQ(solver.check(), core::CheckResult::unsat);
    }

    TEST(Z3Solver, SharesSizedArrayAggregatesAcrossScopesAndReset) {
      core::Context context;
      const auto &arrays = context.SizedArray;
      auto number = [&](int n) { return integer(context, std::to_string(n)); };
      auto a = arrays.constant("a", context.Int.sort());
      auto n = arrays.size(a);
      auto v = context.Int.constant("v");
      auto sum = arrays.sum(a, number(0), n);
      auto count = arrays.count(a, number(0), n, v);
      Solver solver(context);
      solver.set_timeout(3000);
      solver.add({context.eq(n, number(2)), context.eq(v, number(-3))});
      solver.push();
      solver.add({context.eq(count, number(2)), context.distinct(sum, number(-6))});
      EXPECT_EQ(solver.check(), core::CheckResult::unsat);
      solver.pop();
      solver.add(context.eq(count, number(2)));
      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      EXPECT_TRUE(solver.model()->eval(sum)->equals(context.Int.value("-6")));
      EXPECT_TRUE(solver.model()->eval(count)->equals(context.Int.value("2")));
      auto clone = solver.clone();
      clone->add(context.distinct(sum, number(-6)));
      EXPECT_EQ(clone->check(), core::CheckResult::unsat);
      solver.reset();
      solver.add(context.eq(n, number(0)));
      EXPECT_EQ(solver.check({context.distinct(count, number(0))}), core::CheckResult::unsat);
      EXPECT_EQ(solver.check({context.distinct(sum, number(0))}), core::CheckResult::unsat);
    }

    TEST(Z3Solver, PreservesSizedArrayAggregatesAcrossNestedStores) {
      core::Context context;
      const auto &arrays = context.SizedArray;
      auto number = [&](int n) { return integer(context, std::to_string(n)); };
      auto a = arrays.constant("a", context.Int.sort());
      auto i = context.Int.constant("i");
      auto updated = arrays.store(arrays.store(a, i, number(9)), i, number(-2));
      updated = arrays.store(arrays.store(updated, number(-1), number(0)), number(2), number(0));
      Solver solver(context);
      solver.set_timeout(3000);
      solver.add({context.eq(arrays.size(a), number(2)), context.eq(i, number(1))});
      auto expected = context.And({context.eq(arrays.sum(updated, number(1), number(2)), number(-2)),
                                   context.eq(arrays.count(updated, number(1), number(2), number(-2)), number(1)),
                                   context.eq(arrays.count(updated, number(-3), number(8), number(0)),
                                              arrays.count(a, number(0), number(1), number(0)))});
      solver.add(context.Not(expected));
      EXPECT_EQ(solver.check(), core::CheckResult::unsat);
    }

    TEST(Z3Solver, ProvesSizedArrayAggregatePrefixStepsForSymbolicArrays) {
      core::Context context;
      const auto &arrays = context.SizedArray;
      auto a = arrays.constant("a", context.Int.sort());
      auto i = context.Int.constant("i"), v = context.Int.constant("v");
      auto zero = integer(context, "0"), one = integer(context, "1");
      auto next = context.add(i, one);
      auto valid = context.And(context.le(zero, i), context.lt(i, arrays.size(a)));
      auto element = arrays.select(a, i, zero);
      auto hit = context.ite(context.eq(element, v), one, zero);
      auto sum_step = context.eq(arrays.sum(a, zero, next), context.add(arrays.sum(a, zero, i), element));
      auto count_step = context.eq(arrays.count(a, zero, next, v), context.add(arrays.count(a, zero, i, v), hit));
      Solver solver(context);
      solver.set_timeout(3000);
      solver.add(context.Not(context.forall({i}, context.implies(valid, context.And(sum_step, count_step)))));
      EXPECT_EQ(solver.check(), core::CheckResult::unsat);
    }

    TEST(Z3Solver, KeepsSizedArrayAggregateBoundsAndTargetsUnderBinders) {
      core::Context context;
      const auto &arrays = context.SizedArray;
      auto number = [&](int n) { return integer(context, std::to_string(n)); };
      auto a = arrays.value(context.Int.sort(), {context.Int.value("2"), context.Int.value("3")})->expr();
      auto i = context.Int.constant("i"), v = context.Int.constant("v");
      auto prefix = arrays.sum(a, number(0), i);
      auto count = arrays.count(a, i, number(2), v);
      auto match = context.And({context.eq(i, number(1)), context.eq(v, number(3)),
                                context.Or(context.distinct(prefix, number(2)), context.distinct(count, number(1)))});
      Solver solver(context);
      solver.set_timeout(3000);
      solver.add(context.exists({i}, context.exists({v}, match)));
      EXPECT_EQ(solver.check(), core::CheckResult::unsat);
    }

    TEST(Z3Solver, RestrictsSizedArrayQuantifiersToNonnegativeSizes) {
      core::Context context;
      auto array = context.SizedArray.constant("array", context.Int.sort());
      auto negative = context.lt(context.SizedArray.size(array), integer(context, "0"));

      Solver solver(context);
      solver.add(context.exists({array}, negative));

      EXPECT_EQ(solver.check(), core::CheckResult::unsat);
    }

    TEST(Z3Solver, UsesExtensionalSizedArrayEqualityEverywhere) {
      core::Context context;
      auto left = context.SizedArray.constant("left", context.Int.sort());
      auto right = context.SizedArray.constant("right", context.Int.sort());
      auto function = context.UF.constant("function", {left->sort()}, context.Int.sort());
      auto zero = integer(context, "0");
      auto one = integer(context, "1");
      auto fallback = integer(context, "99");
      auto same_visible_value = context.And({context.eq(context.SizedArray.size(left), one),
                                             context.eq(context.SizedArray.size(right), one),
                                             context.eq(context.SizedArray.select(left, zero, fallback),
                                                        context.SizedArray.select(right, zero, fallback))});

      Solver equality(context);
      equality.add({same_visible_value, context.distinct(left, right)});
      EXPECT_EQ(equality.check(), core::CheckResult::unsat);

      Solver congruence(context);
      congruence.add({same_visible_value,
                      context.distinct(context.apply(function, {left}), context.apply(function, {right}))});
      EXPECT_EQ(congruence.check(), core::CheckResult::unsat);
    }

    TEST(Z3Model, MaterializesSizedArrayValues) {
      core::Context context;
      auto array = context.SizedArray.constant("array", context.Int.sort());
      auto fallback = integer(context, "0");
      Solver solver(context);
      solver.add(
              {context.eq(context.SizedArray.size(array), integer(context, "2")),
               context.eq(context.SizedArray.select(array, integer(context, "0"), fallback), integer(context, "10")),
               context.eq(context.SizedArray.select(array, integer(context, "1"), fallback), integer(context, "20"))});

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto value = std::dynamic_pointer_cast<core::SizedArrayValue>(solver.model()->value(array));

      ASSERT_NE(value, nullptr);
      ASSERT_EQ(value->size(), 2);
      EXPECT_TRUE(value->elements().at(0)->equals(context.Int.value("10")));
      EXPECT_TRUE(value->elements().at(1)->equals(context.Int.value("20")));
    }

    TEST(Z3Model, MaterializesNestedSizedArrayValues) {
      core::Context context;
      auto inner_sort = context.SizedArray.sort(context.Int.sort());
      auto outer = context.SizedArray.constant("outer", inner_sort);
      auto empty_inner = context.SizedArray.value(context.Int.sort(), {})->expr();
      auto inner = context.SizedArray.select(outer, integer(context, "0"), empty_inner);
      Solver solver(context);
      solver.add({context.eq(context.SizedArray.size(outer), integer(context, "1")),
                  context.eq(context.SizedArray.size(inner), integer(context, "1")),
                  context.eq(context.SizedArray.select(inner, integer(context, "0"), integer(context, "0")),
                             integer(context, "7"))});

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto outer_value = std::dynamic_pointer_cast<core::SizedArrayValue>(solver.model()->value(outer));
      ASSERT_NE(outer_value, nullptr);
      ASSERT_EQ(outer_value->size(), 1);
      auto inner_value = std::dynamic_pointer_cast<core::SizedArrayValue>(outer_value->elements().front());
      ASSERT_NE(inner_value, nullptr);
      ASSERT_EQ(inner_value->size(), 1);
      EXPECT_TRUE(inner_value->elements().front()->equals(context.Int.value("7")));
    }

    TEST(Z3Solver, EncodesAndDecodesEnumerations) {
      core::Context context;
      auto color = context.enumeration("Color", {"red", "green", "blue"});
      auto status = context.enumeration("Status", {"red", "green"});
      auto value = color.constant("value");
      auto current_status = status.constant("current_status");

      Solver exhaustive_solver(context);
      exhaustive_solver.add({context.distinct(value, color.member("red")),
                             context.distinct(value, color.member("green")),
                             context.distinct(value, color.member("blue"))});
      EXPECT_EQ(exhaustive_solver.check(), core::CheckResult::unsat);

      Solver model_solver(context);
      model_solver.add({context.eq(value, color.member("green")), context.eq(current_status, status.member("red"))});
      ASSERT_EQ(model_solver.check(), core::CheckResult::sat);

      auto model = model_solver.model();
      auto decoded = std::dynamic_pointer_cast<core::EnumValue>(model->value(value));
      ASSERT_TRUE(decoded);
      EXPECT_EQ(decoded->member(), "green");
      auto universe_values = model->universe(color.sort())->values();
      ASSERT_TRUE(universe_values);
      EXPECT_EQ(universe_values->size(), 3);
      auto decoded_status = std::dynamic_pointer_cast<core::EnumValue>(model->value(current_status));
      ASSERT_TRUE(decoded_status);
      EXPECT_EQ(decoded_status->member(), "red");
    }

    TEST(Z3Solver, UsesEnumerationsInFunctionsAndArrays) {
      core::Context context;
      auto color = context.enumeration("Color", {"red", "green"});
      auto allowed = context.UF.constant("allowed", {color.sort()}, context.Bool.sort());
      auto colors = context.Array.constant("colors", context.Int.sort(), color.sort());
      auto zero = integer(context, "0");
      Solver solver(context);

      solver.add({context.apply(allowed, {color.member("green")}),
                  context.Not(context.apply(allowed, {color.member("red")})),
                  context.eq(context.select(colors, zero), color.member("red")),
                  context.eq(context.select(context.store(colors, zero, color.member("green")), zero),
                             color.member("green"))});

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto model = solver.model();
      auto allowed_green =
              std::dynamic_pointer_cast<core::BoolValue>(model->eval(context.apply(allowed, {color.member("green")})));
      ASSERT_TRUE(allowed_green);
      EXPECT_TRUE(allowed_green->value());

      auto function = std::dynamic_pointer_cast<core::FunctionValue>(model->value(allowed));
      auto green = std::dynamic_pointer_cast<core::Literal>(color.member("green"))->value();
      ASSERT_TRUE(function);
      auto applied = std::dynamic_pointer_cast<core::BoolValue>(function->apply({green}));
      ASSERT_TRUE(applied);
      EXPECT_TRUE(applied->value());

      auto array = std::dynamic_pointer_cast<core::ArrayValue>(model->value(colors));
      ASSERT_TRUE(array);
      EXPECT_TRUE(array->select(context.Int.value("0"))
                          ->equals(std::dynamic_pointer_cast<core::Literal>(color.member("red"))->value()));
    }

    TEST(Z3Model, ProvidesBoolAndIntUniverses) {
      core::Context context;
      Solver solver(context);

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto model = solver.model();
      auto bool_universe = model->universe(context.Bool.sort());
      auto int_universe = model->universe(context.Int.sort());

      EXPECT_TRUE(bool_universe->is_bool());
      EXPECT_EQ(bool_universe->size(), 2);
      EXPECT_TRUE(int_universe->is_int());
      EXPECT_FALSE(int_universe->size().has_value());
    }

    TEST(Z3Model, DecodesFiniteFunctionEntriesAndDefault) {
      core::Context context;
      Solver solver(context);
      auto function = context.UF.constant("f", {context.Int.sort()}, context.Int.sort());
      auto at_one = context.apply(function, {integer(context, "1")});
      auto at_two = context.apply(function, {integer(context, "2")});
      auto at_three = context.apply(function, {integer(context, "3")});
      solver.add({context.eq(at_one, integer(context, "10")), context.eq(at_two, integer(context, "20"))});

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto model = solver.model();
      auto value = std::dynamic_pointer_cast<core::FunctionValue>(model->value(function));

      ASSERT_NE(value, nullptr);
      EXPECT_TRUE(value->apply({context.Int.value("1")})->equals(context.Int.value("10")));
      EXPECT_TRUE(value->apply({context.Int.value("2")})->equals(context.Int.value("20")));
      EXPECT_TRUE(value->apply({context.Int.value("3")})->equals(model->eval(at_three)));
    }

    TEST(Z3Model, DecodesArgumentDependentAndReferencedFunctions) {
      core::Context context;
      Solver solver(context);
      auto x = context.constant("x", context.Int.sort());
      auto g = context.UF.constant("g", {context.Int.sort()}, context.Int.sort());
      auto f = context.UF.constant("f", {context.Int.sort()}, context.Int.sort());
      solver.add({context.forall({x}, context.eq(context.apply(g, {x}), x)),
                  context.forall({x}, context.eq(context.apply(f, {x}),
                                                 context.add(context.apply(g, {x}), integer(context, "1"))))});

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto model = solver.model();
      auto g_value = std::dynamic_pointer_cast<core::FunctionValue>(model->value(g));
      auto f_value = std::dynamic_pointer_cast<core::FunctionValue>(model->value(f));

      ASSERT_NE(g_value, nullptr);
      ASSERT_NE(f_value, nullptr);
      EXPECT_TRUE(g_value->apply({context.Int.value("4")})->equals(context.Int.value("4")));
      EXPECT_TRUE(f_value->apply({context.Int.value("4")})->equals(context.Int.value("5")));
    }

    TEST(Z3Model, DecodesBitVectorFunctions) {
      core::Context context;
      Solver solver(context);
      auto x = context.BitVec.constant("x", 8);
      auto next = context.UF.constant("next", {x->sort()}, x->sort());
      auto one = context.BitVec.value("1", 8);
      solver.add(context.forall({x}, context.eq(context.apply(next, {x}), context.BitVec.add(x, one->expr()))));

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto value = std::dynamic_pointer_cast<core::FunctionValue>(solver.model()->value(next));
      ASSERT_TRUE(value);
      EXPECT_TRUE(value->apply({context.BitVec.value("255", 8)})->equals(context.BitVec.value("0", 8)));
    }

    TEST(Z3Model, DecodesFunctionParametersInDeclarationOrder) {
      core::Context context;
      Solver solver(context);
      auto x = context.constant("x", context.Int.sort());
      auto y = context.constant("y", context.Int.sort());
      auto difference = context.UF.constant("difference", {context.Int.sort(), context.Int.sort()}, context.Int.sort());
      solver.add(context.forall({x, y}, context.eq(context.apply(difference, {x, y}), context.sub(x, y))));

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto value = std::dynamic_pointer_cast<core::FunctionValue>(solver.model()->value(difference));

      ASSERT_NE(value, nullptr);
      auto first = value->apply({context.Int.value("7"), context.Int.value("2")});
      auto second = value->apply({context.Int.value("2"), context.Int.value("7")});
      EXPECT_TRUE(first->equals(context.Int.value("5"))) << first->to_string() << " from " << value->to_string();
      EXPECT_TRUE(second->equals(context.Int.value("-5"))) << second->to_string() << " from " << value->to_string();
    }

    TEST(Z3Model, DecodesBooleanFunctionValues) {
      core::Context context;
      Solver solver(context);
      auto predicate = context.UF.constant("p", {context.Int.sort()}, context.Bool.sort());
      solver.add({context.apply(predicate, {integer(context, "1")}),
                  context.Not(context.apply(predicate, {integer(context, "2")}))});

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto value = std::dynamic_pointer_cast<core::FunctionValue>(solver.model()->value(predicate));

      ASSERT_NE(value, nullptr);
      EXPECT_TRUE(value->apply({context.Int.value("1")})->equals(context.Bool.value(true)));
      EXPECT_TRUE(value->apply({context.Int.value("2")})->equals(context.Bool.value(false)));
    }

    TEST(Z3Model, FunctionValuesOutliveTheSolverAndNativeModel) {
      core::Context context;
      std::shared_ptr<core::FunctionValue> saved;

      {
        Solver solver(context);
        auto x = context.constant("x", context.Int.sort());
        auto function = context.UF.constant("identity", {context.Int.sort()}, context.Int.sort());
        solver.add(context.forall({x}, context.eq(context.apply(function, {x}), x)));

        ASSERT_EQ(solver.check(), core::CheckResult::sat);
        saved = std::dynamic_pointer_cast<core::FunctionValue>(solver.model()->value(function));
      }

      ASSERT_NE(saved, nullptr);
      EXPECT_TRUE(saved->apply({context.Int.value("7")})->equals(context.Int.value("7")));
    }

    TEST(Z3Model, DecodesArrayStoreChainsAndDefaults) {
      core::Context context;
      Solver solver(context);
      auto array = context.Array.constant("a", context.Int.sort(), context.Int.sort());
      auto at_one = context.select(array, integer(context, "1"));
      auto at_two = context.select(array, integer(context, "2"));
      auto at_three = context.select(array, integer(context, "3"));
      solver.add({context.eq(at_one, integer(context, "10")), context.eq(at_two, integer(context, "20"))});

      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      auto model = solver.model();
      auto value = std::dynamic_pointer_cast<core::ArrayValue>(model->value(array));

      ASSERT_NE(value, nullptr);
      EXPECT_TRUE(value->select(context.Int.value("1"))->equals(context.Int.value("10")));
      EXPECT_TRUE(value->select(context.Int.value("2"))->equals(context.Int.value("20")));
      EXPECT_TRUE(value->select(context.Int.value("3"))->equals(model->eval(at_three)));
    }

    TEST(Z3Model, DecodesArgumentDependentArrayLambdas) {
      core::Context context;
      ::z3::context native_context;
      ::z3::solver native_solver(native_context);
      ASSERT_EQ(native_solver.check(), ::z3::sat);
      auto native_model = native_solver.get_model();
      auto index = native_context.int_const("i");
      auto native_array = ::z3::lambda(index, index + 1);
      auto sort = context.Array.sort(context.Int.sort(), context.Int.sort());
      ExprEncoder encoder(context, native_context);
      ModelDecoder decoder(context, native_model, encoder);

      auto value = std::dynamic_pointer_cast<core::ArrayValue>(decoder.decode(native_array, sort));

      ASSERT_NE(value, nullptr);
      EXPECT_TRUE(value->select(context.Int.value("4"))->equals(context.Int.value("5")));
      EXPECT_TRUE(value->select(context.Int.value("-2"))->equals(context.Int.value("-1")));
    }

    TEST(Z3Model, DecodesNestedArrayLambdas) {
      core::Context context;
      ::z3::context native_context;
      ::z3::solver native_solver(native_context);
      ASSERT_EQ(native_solver.check(), ::z3::sat);
      auto native_model = native_solver.get_model();
      auto outer_index = native_context.int_const("i");
      auto inner_index = native_context.bool_const("b");
      auto inner = ::z3::lambda(inner_index, ::z3::ite(inner_index, outer_index, native_context.int_val(0)));
      auto outer = ::z3::lambda(outer_index, inner);
      auto inner_sort = context.Array.sort(context.Bool.sort(), context.Int.sort());
      auto outer_sort = context.Array.sort(context.Int.sort(), inner_sort);
      ExprEncoder encoder(context, native_context);
      ModelDecoder decoder(context, native_model, encoder);

      auto outer_value = std::dynamic_pointer_cast<core::ArrayValue>(decoder.decode(outer, outer_sort));
      ASSERT_NE(outer_value, nullptr);
      auto inner_value = std::dynamic_pointer_cast<core::ArrayValue>(outer_value->select(context.Int.value("7")));

      ASSERT_NE(inner_value, nullptr);
      EXPECT_TRUE(inner_value->select(context.Bool.value(true))->equals(context.Int.value("7")));
      EXPECT_TRUE(inner_value->select(context.Bool.value(false))->equals(context.Int.value("0")));
    }

    TEST(Z3Model, DecodesFunctionBackedArrays) {
      core::Context context;
      ::z3::context native_context;
      ::z3::solver native_solver(native_context);
      auto function = native_context.function("f", native_context.int_sort(), native_context.int_sort());
      native_solver.add(function(1) == 10);
      native_solver.add(function(2) == 20);
      ASSERT_EQ(native_solver.check(), ::z3::sat);
      auto native_model = native_solver.get_model();
      auto native_array = ::z3::as_array(function);
      auto sort = context.Array.sort(context.Int.sort(), context.Int.sort());
      ExprEncoder encoder(context, native_context);
      ModelDecoder decoder(context, native_model, encoder);

      auto value = std::dynamic_pointer_cast<core::ArrayValue>(decoder.decode(native_array, sort));

      ASSERT_NE(value, nullptr);
      EXPECT_TRUE(value->select(context.Int.value("1"))->equals(context.Int.value("10")));
      EXPECT_TRUE(value->select(context.Int.value("2"))->equals(context.Int.value("20")));
    }

    TEST(Z3Model, DecodesArrayValuedFunctions) {
      core::Context context;
      ::z3::context native_context;
      ::z3::solver native_solver(native_context);
      auto native_array_sort = native_context.array_sort(native_context.int_sort(), native_context.int_sort());
      auto function = native_context.function("arrays", native_context.int_sort(), native_array_sort);
      native_solver.add(::z3::select(function(1), 2) == 12);
      native_solver.add(::z3::select(function(1), 3) == 13);
      ASSERT_EQ(native_solver.check(), ::z3::sat);
      auto native_model = native_solver.get_model();
      ExprEncoder encoder(context, native_context);
      ModelDecoder decoder(context, native_model, encoder);

      auto function_value = std::dynamic_pointer_cast<core::FunctionValue>(decoder.function(function));
      ASSERT_NE(function_value, nullptr);
      auto array_value = std::dynamic_pointer_cast<core::ArrayValue>(function_value->apply({context.Int.value("1")}));

      ASSERT_NE(array_value, nullptr);
      EXPECT_TRUE(array_value->select(context.Int.value("2"))->equals(context.Int.value("12")));
      EXPECT_TRUE(array_value->select(context.Int.value("3"))->equals(context.Int.value("13")));
    }

    TEST(Z3Model, DecodesArrayValuedFunctionApplicationsAsArrays) {
      core::Context context;
      ::z3::context native_context;
      ::z3::solver native_solver(native_context);
      auto native_array_sort = native_context.array_sort(native_context.bool_sort(), native_context.int_sort());
      auto function = native_context.function("arrays", native_context.int_sort(), native_array_sort);
      native_solver.add(::z3::select(function(1), native_context.bool_val(true)) == 7);
      ASSERT_EQ(native_solver.check(), ::z3::sat);
      auto native_model = native_solver.get_model();
      auto sort = context.Array.sort(context.Bool.sort(), context.Int.sort());
      ExprEncoder encoder(context, native_context);
      ModelDecoder decoder(context, native_model, encoder);

      auto value = std::dynamic_pointer_cast<core::ArrayValue>(decoder.decode(function(1), sort));

      ASSERT_NE(value, nullptr);
      EXPECT_TRUE(value->select(context.Bool.value(true))->equals(context.Int.value("7")));
    }

    TEST(Z3Model, ArrayValuesOutliveTheSolverAndNativeModel) {
      core::Context context;
      std::shared_ptr<core::ArrayValue> saved;

      {
        Solver solver(context);
        auto array = context.Array.constant("a", context.Int.sort(), context.Int.sort());
        solver.add(context.eq(context.select(array, integer(context, "1")), integer(context, "10")));

        ASSERT_EQ(solver.check(), core::CheckResult::sat);
        saved = std::dynamic_pointer_cast<core::ArrayValue>(solver.model()->value(array));
      }

      ASSERT_NE(saved, nullptr);
      EXPECT_TRUE(saved->select(context.Int.value("1"))->equals(context.Int.value("10")));
    }

    TEST(Z3Solver, FindsCounterexamplesToQuantifiedPropertiesAfterArrayUpdates) {
      core::Context context;
      auto i = context.Int.constant("i");
      auto n = context.Int.constant("n");
      auto a = context.Array.constant("a", context.Int.sort(), context.Int.sort());
      auto zero = integer(context, "0");
      auto one = integer(context, "1");
      auto two = integer(context, "2");
      auto hypothesis = [&](const core::Expr &position, const core::Expr &array) {
        auto j = context.fresh_constant("j", context.Int.sort());
        auto active = context.ge(position, one);
        auto left = context.le(context.add(position, j), zero);
        auto right = context.le(j, zero);
        auto value = context.lt(context.select(array, j), two);
        auto body = context.Or(
                context.And(active,
                            context.Or(context.And(right, context.Or(left, context.And(context.Not(left), value))),
                                       context.Not(right))),
                context.Not(active));
        return context.And(context.Or(active, context.Not(active)), context.forall({j}, body));
      };
      Solver solver(context);
      solver.set_timeout(1000);
      auto guard = context.And({context.lt(i, n), context.ge(i, zero), context.ge(context.sub(n, i), zero)});
      auto transition = context.implies(context.And(guard, hypothesis(i, a)),
                                        hypothesis(context.add(i, one), context.store(a, i, zero)));
      solver.add(context.Not(transition));
      // i=1 and a[-1]=2 witness failure: the update writes position +1, while
      // this candidate incorrectly extends its initialized range to position -1.
      EXPECT_EQ(solver.check(), core::CheckResult::sat);
    }

    TEST(Z3Solver, ReencodesFixedArrayValuesAfterTheirOriginalSolverDies) {
      core::Context context;
      std::shared_ptr<core::ArrayValue> saved;
      auto a = context.Array.constant("a", context.Int.sort(), context.Bool.sort());
      {
        Solver solver(context);
        auto value = context.store(context.Array.constant(context.Int.sort(), context.Bool.False()),
                                   integer(context, "-123"), context.Bool.True());
        solver.add(context.eq(a, value));
        ASSERT_EQ(solver.check(), core::CheckResult::sat);
        saved = std::dynamic_pointer_cast<core::ArrayValue>(solver.model()->value(a));
      }
      ASSERT_NE(saved, nullptr);
      Solver solver(context);
      solver.add(context.Not(context.select(saved->expr(), integer(context, "-123"))));
      EXPECT_EQ(solver.check(), core::CheckResult::unsat);
      solver.reset();
      auto i = context.Int.constant("i");
      solver.add(context.select(saved->expr(), i));
      ASSERT_EQ(solver.check(), core::CheckResult::sat);
      EXPECT_TRUE(solver.model()->value(i)->equals(context.Int.value("-123")));
    }

  } // namespace
} // namespace termface::solvers::z3
