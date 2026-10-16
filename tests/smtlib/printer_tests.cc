// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include "termface/smtlib.hh"

namespace termface::smtlib {
  namespace {

    TEST(SmtlibPrinter, PrintsCanonicalSpacing) {
      auto script = parse_script("; comment\n (declare-fun  P ( Int ) Bool)\n(assert\n(P 1)) (check-sat)");
      EXPECT_EQ(to_string(script), "(declare-fun P (Int) Bool)\n(assert (P 1))\n(check-sat)\n");
      EXPECT_EQ(to_string(script.commands[0]), "(declare-fun P (Int) Bool)");
      EXPECT_EQ(to_string(parse_script("")), "");
    }

    TEST(SmtlibPrinter, RoundTripsEveryTermForm) {
      for(const auto &text:
          {"42", "0.00100", "#x00AF", "#b0010", R"("hello ""world""\n")", "|forall|", "true", "(_ bv123 128)",
           "(_ is cons)", "(as nil (List Int))", "((as const (Array Int Int)) 0)", "((_ extract 7 0) bits)",
           "(let ((x 1) (y x)) (or (P x) (not (Q y))))", "(forall ((x Int)) (exists ((y Int)) (= x y)))",
           "(lambda ((x Int)) (+ x 1))", "(match xs ((nil 0) ((cons x _) x) (_ 1)))",
           "(! (P x) :named |a clause| :pattern ((P x)) :custom :data (let :key 4))"}) {
        SCOPED_TRACE(text);
        auto term = parse_term(text);
        auto printed = to_string(term);
        EXPECT_EQ(printed, text);
        EXPECT_EQ(to_string(parse_term(printed)), printed);
      }
    }

    TEST(SmtlibPrinter, RoundTripsEveryCommandForm) {
      const std::vector<std::string> commands = {
              "(assert (or (P 1) (Q 2)))",
              "(check-sat)",
              "(check-sat-assuming ())",
              "(check-sat-assuming (p (not q)))",
              "(declare-const x Int)",
              "(declare-fun P (Int Bool) Bool)",
              "(declare-fun p () Bool)",
              "(declare-sort U 0)",
              "(declare-sort-parameter T)",
              "(define-const one Int 1)",
              "(define-fun f ((x Int)) Int (+ x 1))",
              "(define-fun-rec f ((x Int)) Int (ite (= x 0) 1 (f (- x 1))))",
              "(define-funs-rec ((f ((x Int)) Bool) (g ((x Int)) Bool)) ((g x) (f x)))",
              "(define-sort A (T) (Array Int T))",
              "(define-sort I () Int)",
              "(declare-datatype Color ((red) (green) (blue)))",
              "(declare-datatype List (par (T) ((nil) (cons (head T) (tail (List T))))))",
              "(declare-datatypes ((Tree 0) (Forest 0)) (((node (children Forest))) ((empty) (next (tree Tree) (rest "
              "Forest)))))",
              R"((echo "She said ""yes""."))",
              "(exit)",
              "(get-assertions)",
              "(get-assignment)",
              "(get-info :name)",
              "(get-model)",
              "(get-option :produce-models)",
              "(get-proof)",
              "(get-unsat-assumptions)",
              "(get-unsat-core)",
              "(get-value (x (f x)))",
              "(pop 2)",
              "(push 999999999999999999999999)",
              "(reset)",
              "(reset-assertions)",
              "(set-info :status sat)",
              "(set-info :custom)",
              "(set-logic HORN)",
              "(set-option :produce-models true)"};
      for(const auto &text: commands) {
        SCOPED_TRACE(text);
        auto script = parse_script(text);
        ASSERT_EQ(script.commands.size(), 1);
        EXPECT_EQ(to_string(script.commands.front()), text);
        EXPECT_EQ(to_string(parse_script(to_string(script))), to_string(script));
      }
    }

    TEST(SmtlibPrinter, RoundTripsSorts) {
      for(const auto &text: {"Int", "|a sort|", "(_ BitVec 32)", "(Array Int (List (_ BitVec 8)))"}) {
        EXPECT_EQ(to_string(parse_sort(text)), text);
      }
    }

    TEST(SmtlibPrinter, RetainsAstAfterParserAndSourceOwnerAreDestroyed) {
      auto script = parse_script("(assert (! |p q| :named |source 1|))", "owned.smt2");
      auto &term = std::get<Assert>(script.commands[0].value).term;
      EXPECT_EQ(term->span.source->name, "owned.smt2");
      EXPECT_EQ(term->span.text(), "(! |p q| :named |source 1|)");
      EXPECT_EQ(to_string(script), "(assert (! |p q| :named |source 1|))\n");
      EXPECT_THROW(to_string(Term{}), std::invalid_argument);
    }

  } // namespace
} // namespace termface::smtlib
