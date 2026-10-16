// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include "termface/smtlib/parser.hh"

namespace termface::smtlib {
  namespace {

    TEST(SmtlibParser, BuildsStructuredGeneralConstraints) {
      auto script = parse_script(R"smt(
        (declare-fun P (Int) Bool)
        (assert (forall ((x Int)) (=> (P x) (or (Q x) (not (R x))))))
        (check-sat)
      )smt",
                                 "general.smt2");
      ASSERT_EQ(script.commands.size(), 3);
      auto &declaration = std::get<DeclareFun>(script.commands[0].value);
      EXPECT_EQ(declaration.symbol.text, "P");
      EXPECT_EQ(declaration.arguments[0].identifier.symbol.text, "Int");
      EXPECT_EQ(declaration.result.identifier.symbol.text, "Bool");
      auto &assertion = std::get<Assert>(script.commands[1].value);
      auto &binder = std::get<Binder>(assertion.term->value);
      EXPECT_EQ(binder.kind, BinderKind::forall);
      ASSERT_EQ(binder.variables.size(), 1);
      EXPECT_EQ(binder.variables[0].symbol.text, "x");
      auto &implication = std::get<Application>(binder.body->value);
      EXPECT_EQ(implication.function.identifier.symbol.text, "=>");
      auto &disjunction = std::get<Application>(implication.arguments[1]->value);
      EXPECT_EQ(disjunction.function.identifier.symbol.text, "or");
      EXPECT_TRUE(std::holds_alternative<CheckSat>(script.commands[2].value));
    }

    TEST(SmtlibParser, PreservesLetBindingsAndShadowingAsSyntax) {
      auto term = parse_term("(let ((x y) (y x)) (exists ((x Int)) (= x y)))");
      auto &let = std::get<Let>(term->value);
      ASSERT_EQ(let.bindings.size(), 2);
      EXPECT_EQ(let.bindings[0].symbol.text, "x");
      EXPECT_EQ(std::get<QualifiedIdentifier>(let.bindings[0].value->value).identifier.symbol.text, "y");
      EXPECT_EQ(let.bindings[1].symbol.text, "y");
      EXPECT_EQ(std::get<Binder>(let.body->value).kind, BinderKind::exists);
      EXPECT_EQ(term->span.text(), "(let ((x y) (y x)) (exists ((x Int)) (= x y)))");
    }

    TEST(SmtlibParser, KeepsIndexedAndQualifiedIdentifiers) {
      auto term = parse_term("((_ extract 7 0) bits)");
      auto &identifier = std::get<Application>(term->value).function.identifier;
      EXPECT_EQ(identifier.symbol.text, "extract");
      ASSERT_EQ(identifier.indices.size(), 2);
      EXPECT_EQ(std::get<Literal>(identifier.indices[0]).text, "7");
      auto sort = parse_sort("(Array Int (_ BitVec 32))");
      EXPECT_EQ(sort.identifier.symbol.text, "Array");
      EXPECT_EQ(sort.arguments[1].identifier.symbol.text, "BitVec");
      EXPECT_EQ(std::get<Literal>(sort.arguments[1].identifier.indices[0]).text, "32");
      term = parse_term("((as const (Array Int Int)) 0)");
      EXPECT_TRUE(std::get<Application>(term->value).function.qualification.has_value());
      term = parse_term("(_ is cons)");
      EXPECT_EQ(std::get<Symbol>(std::get<QualifiedIdentifier>(term->value).identifier.indices[0]).text, "cons");
    }

    TEST(SmtlibParser, PreservesAttributesAndGenericPayloads) {
      auto term = parse_term("(! (P x) :named |clause 1| :pattern ((P x)) :custom :data (let :key 4))");
      auto &annotated = std::get<Annotated>(term->value);
      ASSERT_EQ(annotated.attributes.size(), 4);
      EXPECT_EQ(annotated.attributes[0].keyword.text, ":named");
      EXPECT_EQ(std::get<Token>(annotated.attributes[0].value->value).text, "clause 1");
      EXPECT_FALSE(annotated.attributes[2].value.has_value());
      auto &payload = std::get<std::vector<SExpr>>(annotated.attributes[3].value->value);
      EXPECT_EQ(std::get<Token>(payload[0].value).kind, TokenKind::reserved);
      EXPECT_EQ(std::get<Token>(payload[1].value).kind, TokenKind::keyword);
    }

    TEST(SmtlibParser, ParsesDatatypeAndRecursiveFunctionStructure) {
      auto script = parse_script(R"smt(
        (declare-datatypes ((List 1)) ((par (T) ((nil) (cons (head T) (tail (List T)))))))
        (define-funs-rec ((even ((n Int)) Bool) (odd ((n Int)) Bool))
          ((ite (= n 0) true (odd (- n 1))) (ite (= n 0) false (even (- n 1)))))
      )smt");
      auto &datatype = std::get<DeclareDatatypes>(script.commands[0].value).datatypes[0];
      EXPECT_EQ(datatype.parameters[0].text, "T");
      ASSERT_EQ(datatype.constructors.size(), 2);
      EXPECT_EQ(datatype.constructors[1].selectors[1].symbol.text, "tail");
      auto &functions = std::get<DefineFunsRec>(script.commands[1].value);
      EXPECT_EQ(functions.declarations.size(), 2);
      EXPECT_EQ(functions.bodies.size(), 2);
    }

    TEST(SmtlibParser, ParsesMatchAndLambda) {
      auto term = parse_term("(match xs ((nil 0) ((cons x _) x) (_ 1)))");
      auto &match = std::get<Match>(term->value);
      ASSERT_EQ(match.cases.size(), 3);
      EXPECT_EQ(match.cases[0].pattern.symbol->text, "nil");
      EXPECT_FALSE(match.cases[1].pattern.arguments[1].has_value());
      EXPECT_FALSE(match.cases[2].pattern.symbol.has_value());
      term = parse_term("(lambda ((x Int)) (+ x 1))");
      EXPECT_EQ(std::get<Binder>(term->value).kind, BinderKind::lambda);
    }

    TEST(SmtlibParser, ParsesCommandsIncrementally) {
      Parser parser("(push 1) (assert missing) (pop 1)");
      EXPECT_TRUE(std::holds_alternative<Push>(parser.next_command()->value));
      EXPECT_TRUE(std::holds_alternative<Assert>(parser.next_command()->value));
      EXPECT_TRUE(std::holds_alternative<Pop>(parser.next_command()->value));
      EXPECT_FALSE(parser.next_command().has_value());
      EXPECT_FALSE(parser.next_command().has_value());
      EXPECT_TRUE(parse_script(" ; empty\n").commands.empty());
    }

    TEST(SmtlibParser, ReportsLocatedSyntaxErrors) {
      try {
        parse_script("(assert true)\n(push nope)", "broken.smt2");
        FAIL() << "expected SyntaxError";
      } catch(const SyntaxError &error) {
        EXPECT_EQ(error.span().begin.line, 2);
        EXPECT_EQ(error.span().begin.column, 7);
        EXPECT_EQ(error.span().text(), "nope");
        EXPECT_EQ(error.message(), "expected a numeral");
        EXPECT_NE(std::string(error.what()).find("broken.smt2:2:7:"), std::string::npos);
      }
    }

    TEST(SmtlibParser, RejectsMalformedTermsAndSorts) {
      for(const auto &text:
          {"", "()", "(f)", "(f x", "(forall () true)", "(exists ((x)) x)", "(let () x)", "(let ((x 1 2)) x)", "(! x)",
           "(! x :named :)", "(_ x)", "(as x)", "(match x ())", "(match x (((nil) 0)))", "x y", "(par (T) x)"}) {
        SCOPED_TRACE(text);
        EXPECT_THROW(parse_term(text), SyntaxError);
      }
      for(const auto &text: {"()", "(Array)", "(_ BitVec)", "(Array Int", "Int Bool", "12"}) {
        SCOPED_TRACE(text);
        EXPECT_THROW(parse_sort(text), SyntaxError);
      }
    }

    TEST(SmtlibParser, RejectsMalformedCommandsAndUnknownExtensions) {
      for(const auto &text:
          {"assert true", "(assert)", "(check-sat true)", "(declare-const let Int)", "(declare-fun P Int Bool)",
           "(get-value ())", "(push -1)", "(echo x)", "(set-logic HORN extra)", "(declare-datatype X ())",
           "(declare-datatypes () ())", "(declare-datatypes ((X 0) (Y 0)) (((x))))",
           "(define-funs-rec ((f () Int)) (0 1))", "(rule (P x))", "(|assert| true)"}) {
        SCOPED_TRACE(text);
        EXPECT_THROW(parse_script(text), SyntaxError);
      }
    }

    TEST(SmtlibParser, ParsesNestedSyntax) {
      std::string term = "x";
      for(int i = 0; i < 300; ++i) { term = "(f " + term + ")"; }
      EXPECT_NO_THROW(parse_term(term));
      std::string sort = "Int";
      for(int i = 0; i < 300; ++i) { sort = "(List " + sort + ")"; }
      EXPECT_NO_THROW(parse_sort(sort));
      std::string payload = "x";
      for(int i = 0; i < 300; ++i) { payload = "(" + payload + ")"; }
      EXPECT_NO_THROW(parse_script("(set-info :payload " + payload + ")"));
    }

  } // namespace
} // namespace termface::smtlib
