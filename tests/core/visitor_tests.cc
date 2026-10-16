// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "termface/core/context.hh"
#include "termface/core/visitor.hh"

namespace termface::core {
  namespace {

    class RecordingSortVisitor final: public SortVisitor {
    public:
      void visit(const SortR &) override { visited = "sort"; }
      void visit(const NamedSort &) override { visited = "named"; }

      std::string visited;
    };

    class RecordingExprVisitor final: public ExprVisitor {
    public:
      void visit(const ExprR &) override { visited = "expr"; }
      void visit(const AppExpr &) override { visited = "application"; }
      void visit(const Constant &) override { visited = "constant"; }

      std::string visited;
    };

    TEST(SortVisitor, DispatchesToExactAndInheritedHandlers) {
      Context context;
      RecordingSortVisitor visitor;

      context.Bool.sort()->accept(visitor);
      EXPECT_EQ(visitor.visited, "named");

      context.enumeration("Color", {"red", "green"}).sort()->accept(visitor);
      EXPECT_EQ(visitor.visited, "named");

      auto function_sort =
              std::make_shared<UFSort>(std::vector<Sort>{context.Int.sort()}, context.Bool.sort(), context);
      function_sort->accept(visitor);
      EXPECT_EQ(visitor.visited, "sort");
    }

    TEST(ExprVisitor, DispatchesToExactAndInheritedHandlers) {
      Context context;
      RecordingExprVisitor visitor;

      context.Bool.constant("x")->accept(visitor);
      EXPECT_EQ(visitor.visited, "constant");

      context.Not(context.Bool.constant("x"))->accept(visitor);
      EXPECT_EQ(visitor.visited, "application");

      context.Bool.True()->accept(visitor);
      EXPECT_EQ(visitor.visited, "expr");
    }

  } // namespace
} // namespace termface::core
