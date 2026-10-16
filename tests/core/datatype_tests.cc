// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include "termface/core/context.hh"

namespace termface::core {
  namespace {

    TEST(Datatype, BuildsRecursiveAndMutuallyRecursiveTypes) {
      Context context;
      auto definitions = context.datatypes();
      auto tree = definitions.declare("Tree");
      auto forest = definitions.declare("Forest");
      tree.add_constructor("leaf", {{"value", context.Int.sort()}});
      tree.add_constructor("node", {{"children", forest.ref()}});
      forest.add_constructor("empty");
      forest.add_constructor("cons", {{"head", tree.ref()}, {"tail", forest.ref()}});
      auto types = definitions.build();

      auto empty = types.at("Forest").make("empty");
      auto one = types.at("Tree").make("leaf", {context.Int.value("1")->expr()});
      auto members = types.at("Forest").make("cons", {one, empty});
      auto root = types.at("Tree").make("node", {members});
      EXPECT_EQ(context.to_string(root), "(node (cons (leaf 1) empty))");
      EXPECT_EQ(context.to_string(types.at("Tree").sort()), "Tree");
      EXPECT_EQ(context.to_string(context.eval(types.at("Tree").is("node", root))), "true");
      EXPECT_EQ(context.to_string(context.eval(types.at("Forest").select("head", members))), "(leaf 1)");
      EXPECT_TRUE(root->sort()->equals(types.at("Tree").sort()));
      EXPECT_FALSE(context.eval(types.at("Tree").select("value", root))->is_literal());
    }

    TEST(Datatype, RejectsUninhabitedAndMalformedDeclarations) {
      Context context;
      auto definitions = context.datatypes();
      auto loop = definitions.declare("Loop");
      loop.add_constructor("next", {{"tail", loop.ref()}});
      EXPECT_THROW(definitions.build(), std::invalid_argument);
      loop.add_constructor("end");
      EXPECT_NO_THROW(definitions.build());
      EXPECT_THROW(loop.add_constructor("again"), std::logic_error);
    }

    TEST(Datatype, KeepsDeclarationIdentitySeparateFromNames) {
      Context context;
      auto first_group = context.datatypes();
      auto first = first_group.declare("State");
      first.add_constructor("ready");
      auto first_type = first_group.build().at("State");

      auto second_group = context.datatypes();
      auto second = second_group.declare("State");
      second.add_constructor("ready");
      auto second_type = second_group.build().at("State");

      EXPECT_FALSE(first_type.sort()->equals(second_type.sort()));
      EXPECT_FALSE(first_type.make("ready")->sort()->equals(second_type.make("ready")->sort()));
    }

  } // namespace
} // namespace termface::core
