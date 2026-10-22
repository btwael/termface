// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "termface/smtlib/interpreter.hh"
#include "termface/smtlib/parser.hh"

namespace termface::smtlib {
  namespace {

    class RecordingInterpreter final: public Interpreter {
    public:
      explicit RecordingInterpreter(core::Context &context) : Interpreter(context) {}

      const std::vector<std::string> &terms() const { return _terms; }
      const std::vector<core::Expr> &declared_symbols() const { return _declared_symbols; }
      std::size_t command_count() const { return _command_count; }
      std::size_t check_sat_count() const { return _check_sat_count; }
      bool callbacks_observed_bindings() const { return _callbacks_observed_bindings; }
      bool callbacks_observed_assertions() const { return _callbacks_observed_assertions; }

    protected:
      void on_term(const Term &syntax, const core::Expr &) override { _terms.emplace_back(syntax->span.text()); }

      void on_declare_const(const DeclareConst &, const FunctionBinding &binding) override { _record_binding(binding); }

      void on_declare_fun(const DeclareFun &, const FunctionBinding &binding) override { _record_binding(binding); }

      void on_check_sat(const CheckSat &) override { ++_check_sat_count; }
      void on_assert(const Assert &, const core::Expr &formula) override {
        _callbacks_observed_assertions &= !assertions().empty() && assertions().back().formula == formula;
      }
      void on_command(const Command &) override { ++_command_count; }

    private:
      void _record_binding(const FunctionBinding &binding) {
        _declared_symbols.push_back(binding.symbol);
        _callbacks_observed_bindings &= environment().find_function(binding.name.text) == &binding;
      }

      std::vector<std::string> _terms;
      std::vector<core::Expr> _declared_symbols;
      std::size_t _command_count = 0;
      std::size_t _check_sat_count = 0;
      bool _callbacks_observed_bindings = true;
      bool _callbacks_observed_assertions = true;
    };

    void _expect_interpretation_error(const std::string &text) {
      core::Context context;
      Interpreter interpreter(context);
      EXPECT_THROW(interpreter.interpret(parse_script(text)), InterpretationError);
    }

    TEST(SmtlibInterpreter, ElaboratesBitVectorTerms) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (set-logic HORN)
        (declare-const x (_ BitVec 8))
        (assert (bvsle (bvadd x #x01) ((_ int_to_bv 8) (ubv_to_int #b00000010))))
        (assert (= ((_ extract 3 0) x) (_ bv3 4)))
        (assert (= (bvredor x) (bvredand #xff)))
      )smt"));

      ASSERT_EQ(interpreter.assertions().size(), 3);
      EXPECT_TRUE(interpreter.assertions()[0].formula->sort()->is_bool());
      EXPECT_TRUE(interpreter.assertions()[1].formula->sort()->is_bool());
      EXPECT_TRUE(interpreter.assertions()[2].formula->sort()->is_bool());
      _expect_interpretation_error("(declare-const x (_ BitVec 0))");
      _expect_interpretation_error("(assert (= (_ bv16 4) #b0000))");
    }

    TEST(SmtlibInterpreter, NormalizesNaryBitVectorConcatenation) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (define-fun assembled ((x (_ BitVec 8))) (_ BitVec 32) (concat #x0000 x #x00))
        (assert (= (assembled #x12) #x00001200))
        (assert (= (concat #b1 #b00 #b101 #b0) #b1001010))
      )smt"));

      ASSERT_EQ(interpreter.assertions().size(), 2);
      for(const auto &assertion: interpreter.assertions()) {
        EXPECT_EQ(context.to_string(context.eval(assertion.formula)), "true");
      }
      EXPECT_THROW(parse_script("(assert (= (concat) #b0))"), SyntaxError);
      _expect_interpretation_error("(assert (= (concat #b1) #b1))");
      _expect_interpretation_error("(assert (= (concat #b1 #b0 1) #b10))");
      _expect_interpretation_error("(assert (= (concat true #b1 #b0) #b10))");
    }

    TEST(SmtlibInterpreter, ElaboratesRealAndMixedArithmetic) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (set-logic QF_LIRA)
        (declare-const x Int)
        (declare-const y Real)
        (assert (= y (+ (to_real x) 0.25)))
        (assert (is_int (- y 0.25)))
        (assert (= (to_int (- 0.25)) (- 1)))
        (assert (< (/ y 2.0) 1.5))
      )smt"));

      ASSERT_EQ(interpreter.assertions().size(), 4);
      for(const auto &assertion: interpreter.assertions()) { EXPECT_TRUE(assertion.formula->sort()->is_bool()); }
      _expect_interpretation_error("(assert (= (+ 1 1.0) 2.0))");
      _expect_interpretation_error("(assert (= (to_real 1.0) 1.0))");
      _expect_interpretation_error("(assert (= (div 2.0 1.0) 2.0))");

      core::Context reals_context;
      Interpreter reals(reals_context);
      reals.interpret(parse_script("(set-logic QF_LRA) (declare-const x Real) (assert (< x 1))"));
      EXPECT_TRUE(reals.assertions().front().formula->sort()->is_bool());
    }

    TEST(SmtlibInterpreter, ElaboratesDatatypesAndMatch) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (declare-datatype IntList ((nil) (cons (head Int) (tail IntList))))
        (declare-const xs IntList)
        (assert ((_ is cons) xs))
        (assert (= (head (cons 3 nil)) 3))
        (assert (= (match xs ((nil 0) ((cons x _) x))) (head xs)))
      )smt"));

      ASSERT_EQ(interpreter.assertions().size(), 3);
      EXPECT_EQ(context.to_string(interpreter.assertions()[0].formula), "((_ is cons) xs)");
      EXPECT_EQ(context.to_string(context.eval(interpreter.assertions()[1].formula)), "true");
      EXPECT_TRUE(interpreter.assertions()[2].formula->sort()->is_bool());
      _expect_interpretation_error("(declare-datatype Loop ((next (tail Loop))))");
      _expect_interpretation_error("(declare-datatype List (par (T) ((nil) (cons (head T) (tail (List T))))))");
      _expect_interpretation_error(R"smt(
        (declare-datatype IntList ((nil) (cons (head Int) (tail IntList))))
        (declare-const xs IntList)
        (assert (= (match xs ((nil 0))) 0))
      )smt");
    }

    TEST(SmtlibInterpreter, ElaboratesMutuallyRecursiveDatatypes) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (declare-datatypes ((Tree 0) (Forest 0))
          (((leaf (value Int)) (node (children Forest)))
           ((empty) (next (tree Tree) (rest Forest)))))
        (assert (= (children (node (next (leaf 1) empty))) (next (leaf 1) empty)))
      )smt"));
      ASSERT_EQ(interpreter.assertions().size(), 1);
      EXPECT_EQ(context.to_string(context.eval(interpreter.assertions()[0].formula)), "true");
    }

    TEST(SmtlibInterpreter, ElaboratesGeneralConstraintsAndPreservesQuotedNames) {
      core::Context context;
      RecordingInterpreter interpreter(context);
      auto script = parse_script(R"smt(
        (set-logic HORN)
        (declare-fun |state| (Int) Bool)
        (declare-const x Int)
        (assert (=> (state x) (|state| (+ x 1))))
        (check-sat)
      )smt");

      interpreter.interpret(script);

      ASSERT_EQ(interpreter.assertions().size(), 1);
      EXPECT_TRUE(interpreter.assertions()[0].formula->sort()->equals(context.Bool.sort()));
      EXPECT_EQ(interpreter.logic()->text, "HORN");
      EXPECT_EQ(interpreter.command_count(), 5);
      EXPECT_EQ(interpreter.check_sat_count(), 1);
      EXPECT_TRUE(interpreter.callbacks_observed_bindings());
      EXPECT_TRUE(interpreter.callbacks_observed_assertions());
      ASSERT_EQ(interpreter.declared_symbols().size(), 2);
      auto state = std::dynamic_pointer_cast<core::Constant>(interpreter.declared_symbols()[0]);
      auto x = std::dynamic_pointer_cast<core::Constant>(interpreter.declared_symbols()[1]);
      ASSERT_NE(state, nullptr);
      ASSERT_NE(x, nullptr);
      EXPECT_EQ(state->name(), "state");
      EXPECT_EQ(x->name(), "x");
      auto original = interpreter.environment().original_name(interpreter.declared_symbols()[0]);
      ASSERT_NE(original, nullptr);
      EXPECT_EQ(original->text, "state");
      EXPECT_TRUE(original->quoted);
      EXPECT_EQ(interpreter.terms().back(), "(=> (state x) (|state| (+ x 1)))");
      EXPECT_NE(std::find(interpreter.terms().begin(), interpreter.terms().end(), "(+ x 1)"),
                interpreter.terms().end());
    }

    TEST(SmtlibInterpreter, UsesCommandNamesAsOrdinarySymbolsInTerms) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (declare-fun |exit| (Int) Bool)
        (assert (exit 0))
        (exit)
      )smt"));

      ASSERT_EQ(interpreter.assertions().size(), 1);
      EXPECT_NE(interpreter.environment().find_function("exit"), nullptr);
    }

    TEST(SmtlibInterpreter, ExpandsDefinitionsWithoutMergingShadowedParameters) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (define-fun pick ((x Bool)) Bool
          (let ((outer x)) (exists ((x Bool)) (and outer x))))
        (assert (pick false))
        (assert (pick true))
      )smt"));

      ASSERT_EQ(interpreter.assertions().size(), 2);
      for(std::size_t i = 0; i < 2; ++i) {
        auto quantified = std::dynamic_pointer_cast<core::QuantifiedExpr>(interpreter.assertions()[i].formula);
        ASSERT_NE(quantified, nullptr);
        auto body = std::dynamic_pointer_cast<core::AppExpr>(quantified->formula());
        ASSERT_NE(body, nullptr);
        EXPECT_TRUE(body->arguments()[0]->sy_equals(i == 0 ? context.Bool.False() : context.Bool.True()));
        EXPECT_EQ(body->arguments()[1], quantified->variables()[0]);
      }
    }

    TEST(SmtlibInterpreter, ExpandsDefinitionsAndUsesSimultaneousLetBindings) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (declare-const x Int)
        (define-fun inc ((n Int)) Int (+ n 1))
        (assert (= (let ((n 1) (y x)) (inc y)) (+ x 1)))
      )smt"));

      ASSERT_EQ(interpreter.assertions().size(), 1);
      auto equality = std::dynamic_pointer_cast<core::OpAppExpr>(interpreter.assertions()[0].formula);
      ASSERT_TRUE(equality);
      ASSERT_EQ(equality->arguments().size(), 2);
      EXPECT_TRUE(equality->arguments()[0]->sy_equals(equality->arguments()[1]));
      auto definition = interpreter.environment().find_function("inc");
      ASSERT_NE(definition, nullptr);
      ASSERT_TRUE(definition->body);
      ASSERT_EQ(definition->parameters.size(), 1);
      auto parameter = std::dynamic_pointer_cast<core::Constant>(definition->parameters[0]);
      ASSERT_NE(parameter, nullptr);
      EXPECT_EQ(parameter->name(), "n");
      EXPECT_TRUE(definition->range->equals(context.Int.sort()));
    }

    TEST(SmtlibInterpreter, PreservesQuantifiedVariableNames) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (declare-fun predicate (Int) Bool)
        (assert (forall ((|value| Int)) (predicate |value|)))
        (assert (forall ((value Int)) (exists ((value Int)) (= value value))))
      )smt"));

      ASSERT_EQ(interpreter.assertions().size(), 2);
      auto quantified = std::dynamic_pointer_cast<core::QuantifiedExpr>(interpreter.assertions()[0].formula);
      ASSERT_NE(quantified, nullptr);
      ASSERT_EQ(quantified->variables().size(), 1);
      auto variable = std::dynamic_pointer_cast<core::Constant>(quantified->variables()[0]);
      ASSERT_NE(variable, nullptr);
      EXPECT_EQ(variable->name(), "value");
      auto original = interpreter.environment().original_name(quantified->variables()[0]);
      ASSERT_NE(original, nullptr);
      EXPECT_EQ(original->text, "value");
      EXPECT_TRUE(original->quoted);

      auto outer = std::dynamic_pointer_cast<core::QuantifiedExpr>(interpreter.assertions()[1].formula);
      ASSERT_NE(outer, nullptr);
      auto inner = std::dynamic_pointer_cast<core::QuantifiedExpr>(outer->formula());
      ASSERT_NE(inner, nullptr);
      ASSERT_EQ(outer->variables().size(), 1);
      ASSERT_EQ(inner->variables().size(), 1);
      auto outer_variable = std::dynamic_pointer_cast<core::Constant>(outer->variables()[0]);
      auto inner_variable = std::dynamic_pointer_cast<core::Constant>(inner->variables()[0]);
      ASSERT_NE(outer_variable, nullptr);
      ASSERT_NE(inner_variable, nullptr);
      EXPECT_EQ(outer_variable->name(), "value");
      EXPECT_EQ(inner_variable->name(), "value");
    }

    TEST(SmtlibInterpreter, NormalizesSelectedSingletonOperators) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (declare-const condition Bool)
        (declare-const integer Int)
        (assert (and condition))
      )smt"));

      ASSERT_EQ(interpreter.assertions().size(), 1);
      auto condition = interpreter.environment().find_function("condition");
      auto integer = interpreter.environment().find_function("integer");
      ASSERT_NE(condition, nullptr);
      ASSERT_NE(integer, nullptr);
      EXPECT_EQ(interpreter.assertions()[0].formula, condition->symbol);
      EXPECT_EQ(interpreter.interpret_term(parse_term("(or condition)")), condition->symbol);
      EXPECT_EQ(interpreter.interpret_term(parse_term("(+ integer)")), integer->symbol);
      EXPECT_THROW(interpreter.interpret_term(parse_term("(and integer)")), InterpretationError);
      EXPECT_THROW(interpreter.interpret_term(parse_term("(xor condition)")), InterpretationError);
      EXPECT_THROW(interpreter.interpret_term(parse_term("(* integer)")), InterpretationError);
      EXPECT_THROW(interpreter.interpret_term(parse_term("(= integer)")), InterpretationError);
      EXPECT_THROW(interpreter.interpret_term(parse_term("(distinct integer)")), InterpretationError);
    }

    TEST(SmtlibInterpreter, ElaboratesDeclaredAndAliasedSorts) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (declare-sort U 0)
        (declare-sort Box 1)
        (define-sort Bag (T) (Array Int T))
        (declare-const u U)
        (declare-const boxed (Box U))
        (declare-const bag (Bag U))
      )smt"));

      auto u = interpreter.environment().find_function("u");
      auto boxed = interpreter.environment().find_function("boxed");
      auto bag = interpreter.environment().find_function("bag");
      auto bag_definition = interpreter.environment().find_sort("Bag");
      ASSERT_NE(u, nullptr);
      ASSERT_NE(boxed, nullptr);
      ASSERT_NE(bag, nullptr);
      ASSERT_NE(bag_definition, nullptr);
      ASSERT_EQ(bag_definition->parameters.size(), 1);
      auto sort_parameter = std::dynamic_pointer_cast<core::UninterpretedSort>(bag_definition->parameters[0]);
      ASSERT_NE(sort_parameter, nullptr);
      EXPECT_EQ(sort_parameter->name(), "T");
      auto u_sort = std::dynamic_pointer_cast<core::UninterpretedSort>(u->range);
      auto box_sort = std::dynamic_pointer_cast<core::UninterpretedSort>(boxed->range);
      auto bag_sort = std::dynamic_pointer_cast<core::ArraySort>(bag->range);
      ASSERT_TRUE(u_sort);
      ASSERT_TRUE(box_sort);
      ASSERT_TRUE(bag_sort);
      ASSERT_EQ(box_sort->arguments().size(), 1);
      EXPECT_EQ(u_sort->name(), "U");
      EXPECT_EQ(box_sort->name(), "Box");
      EXPECT_TRUE(box_sort->arguments()[0]->equals(u_sort));
      EXPECT_TRUE(bag_sort->index()->equals(context.Int.sort()));
      EXPECT_TRUE(bag_sort->element()->equals(u_sort));
    }

    TEST(SmtlibInterpreter, ElaboratesSizedArraySortsAndOperations) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (define-sort Buffer (T) (SizedArray T))
        (declare-const buffer (Buffer Int))
        (assert (= (SizedArray.size buffer) 2))
        (assert (= (SizedArray.select buffer 0 99) 10))
        (assert (= (SizedArray.size (SizedArray.store buffer 0 20)) 2))
      )smt"));

      auto buffer = interpreter.environment().find_function("buffer");
      ASSERT_NE(buffer, nullptr);
      auto sort = std::dynamic_pointer_cast<core::SizedArraySort>(buffer->range);
      ASSERT_NE(sort, nullptr);
      EXPECT_TRUE(sort->element()->equals(context.Int.sort()));
      ASSERT_EQ(interpreter.assertions().size(), 3);
      for(const auto &assertion: interpreter.assertions()) {
        EXPECT_TRUE(assertion.formula->sort()->equals(context.Bool.sort()));
      }
    }

    TEST(SmtlibInterpreter, RestoresScopedAssertionsAndDeclarationsOnPop) {
      core::Context context;
      RecordingInterpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (declare-const base Bool)
        (push 1)
        (declare-const temporary Bool)
        (assert temporary)
        (pop 1)
      )smt"));

      EXPECT_NE(interpreter.environment().find_function("base"), nullptr);
      EXPECT_EQ(interpreter.environment().find_function("temporary"), nullptr);
      EXPECT_TRUE(interpreter.assertions().empty());
      EXPECT_EQ(interpreter.environment().level(), 0);
      ASSERT_EQ(interpreter.declared_symbols().size(), 2);
      auto original = interpreter.environment().original_name(interpreter.declared_symbols()[1]);
      ASSERT_NE(original, nullptr);
      EXPECT_EQ(original->text, "temporary");
    }

    TEST(SmtlibInterpreter, HonorsGlobalDeclarationsAndResetAssertions) {
      core::Context context;
      Interpreter interpreter(context);
      interpreter.interpret(parse_script(R"smt(
        (set-option :global-declarations true)
        (push 1)
        (declare-const persistent Bool)
        (assert persistent)
        (reset-assertions)
      )smt"));

      EXPECT_NE(interpreter.environment().find_function("persistent"), nullptr);
      EXPECT_TRUE(interpreter.assertions().empty());
      EXPECT_EQ(interpreter.environment().level(), 0);
    }

    TEST(SmtlibInterpreter, ValidatesNamesScopesSortsAndCommands) {
      for(const auto &text: {
                  "(assert missing)",
                  "(assert 1)",
                  "(declare-const x Int) (declare-const |x| Int)",
                  "(declare-fun p (Int) Bool) (assert p)",
                  "(declare-fun p (Int) Bool) (assert (p true))",
                  "(declare-const x Missing)",
                  "(pop 1)",
                  "(exit) (assert true)",
                  "(assert 1.5)",
                  "(assert (lambda ((x Int)) true))",
                  "(assert (! true :named 1))",
          }) {
        SCOPED_TRACE(text);
        _expect_interpretation_error(text);
      }
    }

    TEST(SmtlibInterpreter, RequiresExplicitHandlersForSolverRequests) {
      core::Context context;
      Interpreter interpreter(context);

      try {
        interpreter.interpret(parse_script("(check-sat)", "request.smt2"));
        FAIL() << "expected InterpretationError";
      } catch(const InterpretationError &error) {
        EXPECT_EQ(error.span().source->name, "request.smt2");
        EXPECT_EQ(error.message(), "check-sat requires an application handler");
      }
    }

  } // namespace
} // namespace termface::smtlib
