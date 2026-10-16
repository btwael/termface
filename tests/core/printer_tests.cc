// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <sstream>
#include <vector>

#include "termface/core/context.hh"
#include "termface/core/printer.hh"

namespace termface::core {
  namespace {

    std::string print_expr(const Expr &expr) {
      std::ostringstream output;
      Printer printer(output);
      printer.print(expr);
      return output.str();
    }

    std::string print_sort(const Sort &sort) {
      std::ostringstream output;
      Printer printer(output);
      printer.print(sort);
      return output.str();
    }

    TEST(Printer, PrintsSorts) {
      Context context;
      auto function_sort =
              std::make_shared<UFSort>(std::vector<Sort>{context.Int.sort()}, context.Bool.sort(), context);
      auto element = std::make_shared<UninterpretedSort>("Element", std::vector<Sort>{}, context);
      auto container = std::make_shared<UninterpretedSort>("Container", std::vector<Sort>{element}, context);
      auto color = context.enumeration("Color", {"red", "green"});

      EXPECT_EQ(print_sort(context.Bool.sort()), "Bool");
      EXPECT_EQ(print_sort(context.Int.sort()), "Int");
      EXPECT_EQ(print_sort(context.Real.sort()), "Real");
      EXPECT_EQ(print_sort(element), "Element");
      EXPECT_EQ(print_sort(container), "(Container Element)");
      EXPECT_EQ(print_sort(color.sort()), "Color");
      EXPECT_EQ(print_sort(function_sort), "(-> Int Bool)");
      EXPECT_EQ(print_sort(context.SizedArray.sort(context.Int.sort())), "(SizedArray Int)");
    }

    TEST(Printer, PrintsAtomicAndApplicationExpressions) {
      Context context;
      Expr x = context.Bool.constant("x");
      auto color = context.enumeration("Color", {"red", "green"});

      EXPECT_EQ(print_expr(x), "x");
      EXPECT_EQ(print_expr(context.Bool.True()), "true");
      EXPECT_EQ(print_expr(context.Real.value("1.25")->expr()), "(/ 125.0 100.0)");
      EXPECT_EQ(print_expr(context.And(x, context.Not(context.Bool.False()))), "(and x (not false))");
      EXPECT_EQ(print_expr(color.member("red")), "red");
      auto array = context.SizedArray.constant("array", context.Int.sort());
      EXPECT_EQ(print_expr(context.SizedArray.size(array)), "(SizedArray.size array)");
    }

    TEST(Printer, PrintsUninterpretedFunctionApplications) {
      Context context;
      auto function_sort =
              std::make_shared<UFSort>(std::vector<Sort>{context.Int.sort()}, context.Bool.sort(), context);
      Expr predicate = context.constant("p", function_sort);
      Expr argument = std::make_shared<Literal>(context.Int.value("42"), context);

      EXPECT_EQ(print_expr(context.apply(predicate, {argument})), "(p 42)");
    }

    TEST(Printer, PrintsQuantifiedExpressionsWithTypedBindings) {
      Context context;
      Expr x = context.Bool.constant("x");

      EXPECT_EQ(print_expr(context.forall({x}, context.Or(x, context.Bool.False()))),
                "(forall ((x Bool)) (or x false))");
    }

    TEST(Printer, ProducesStrings) {
      Context context;
      Expr x = context.Int.constant("x");
      Expr formula = context.lt(x, std::make_shared<Literal>(context.Int.value("42"), context));

      EXPECT_EQ(to_string(formula), "(< x 42)");
      EXPECT_EQ(to_string(context.Array.sort(context.Int.sort(), context.Bool.sort())), "(Array Int Bool)");
    }

    TEST(Context, PrintsExpressionsAndSortsToStrings) {
      Context context;
      Expr x = context.Bool.constant("x");

      EXPECT_EQ(context.to_string(context.Not(x)), "(not x)");
      EXPECT_EQ(context.to_string(context.Bool.sort()), "Bool");
    }

    TEST(Printer, RejectsNullInputs) {
      std::ostringstream output;
      Printer printer(output);

      EXPECT_THROW(printer.print(Expr{}), std::invalid_argument);
      EXPECT_THROW(printer.print(Sort{}), std::invalid_argument);
      EXPECT_THROW(to_string(Expr{}), std::invalid_argument);
      EXPECT_THROW(to_string(Sort{}), std::invalid_argument);
      EXPECT_THROW(Context{}.to_string(Expr{}), std::invalid_argument);
      EXPECT_THROW(Context{}.to_string(Sort{}), std::invalid_argument);
    }

  } // namespace
} // namespace termface::core
