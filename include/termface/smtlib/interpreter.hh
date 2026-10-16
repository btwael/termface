// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

#include "termface/core/context.hh"
#include "termface/smtlib/environment.hh"

namespace termface::smtlib {

  // TODO: probably: we can have two modes: strict smt-lib and non-strict

  //*-- InterpretationError
  class InterpretationError: public std::runtime_error {
  public:
    InterpretationError(std::string message, SourceSpan span);

    const SourceSpan &span() const { return _span; }
    const std::string &message() const { return _message; }

  private:
    SourceSpan _span;
    std::string _message;
  };

  //*-- Assertion
  struct Assertion {
    Term syntax;
    core::Expr formula;
  };

  //*-- Interpreter
  /// Resolves syntax without running a solver. The context must outlive the interpreter and its results.
  class Interpreter {
  public:
    explicit Interpreter(core::Context &context);

    virtual ~Interpreter();

    Interpreter(const Interpreter &) = delete;

    Interpreter &operator=(const Interpreter &) = delete;

    //*- getters

    core::Context &context() const { return _context; }
    const Environment &environment() const { return _environment; }
    const std::vector<Assertion> &assertions() const { return _assertions; }
    const std::optional<Symbol> &logic() const { return _logic; }

    //*- methods

    void interpret(const Script &script);

    void interpret(const Command &command);

    core::Sort interpret_sort(const Sort &sort);

    core::Expr interpret_term(const Term &term);

  protected:
    // Postorder notifications. All recursive interpretation uses these same entry points.
    virtual void on_sort(const Sort &syntax, const core::Sort &result);
    virtual void on_term(const Term &syntax, const core::Expr &result);

    // Declaration callbacks observe an already registered binding.
    virtual void on_declare_sort(const DeclareSort &syntax, const SortBinding &binding);
    virtual void on_define_sort(const DefineSort &syntax, const SortBinding &binding);
    virtual void on_declare_const(const DeclareConst &syntax, const FunctionBinding &binding);
    virtual void on_declare_fun(const DeclareFun &syntax, const FunctionBinding &binding);
    virtual void on_define_const(const DefineConst &syntax, const FunctionBinding &binding);
    virtual void on_define_fun(const DefineFun &syntax, const FunctionBinding &binding);
    virtual void on_assert(const Assert &syntax, const core::Expr &formula);

    // Solver requests must be handled explicitly; defaults throw InterpretationError.
    virtual void on_check_sat(const CheckSat &syntax);
    virtual void on_check_sat_assuming(const CheckSatAssuming &syntax, std::span<const core::Expr> assumptions);
    virtual void on_get_value(const GetValue &syntax, std::span<const core::Expr> terms);
    virtual void on_get_model(const GetModel &syntax);
    virtual void on_request(const Command &syntax);

    virtual void on_push(const Push &syntax, std::size_t levels);
    virtual void on_pop(const Pop &syntax, std::size_t levels);
    virtual void on_reset(const Reset &syntax);
    virtual void on_reset_assertions(const ResetAssertions &syntax);
    virtual void on_set_logic(const SetLogic &syntax);
    virtual void on_set_info(const SetInfo &syntax);
    virtual void on_set_option(const SetOption &syntax);
    virtual void on_echo(const Echo &syntax);
    virtual void on_exit(const Exit &syntax);
    // Called last, for every successfully interpreted command.
    virtual void on_command(const Command &syntax);

  private:
    core::Context &_context;
    Environment _environment;
    std::vector<Assertion> _assertions;
    std::vector<std::size_t> _assertion_levels{0};
    std::optional<Symbol> _logic;
    bool _global_declarations = false;
    bool _started = false;
    bool _exited = false;

    core::Sort _interpret_sort(const Sort &syntax);
    core::Expr _interpret_term(const Term &syntax);
    void _interpret_command(const Command &syntax);
    core::Expr _application(const QualifiedIdentifier &syntax, std::vector<core::Expr> arguments, bool applied);
    core::Expr _builtin(const std::string &name, std::vector<core::Expr> arguments, const SourceSpan &span);
    core::Expr _binder(const Binder &syntax);
    core::Expr _let(const Let &syntax);
    core::Expr _match(const Match &syntax);
    core::Expr _annotated(const Annotated &syntax);
    std::vector<core::Expr> _parameters(const std::vector<SortedVariable> &syntax);
    core::Expr _source_symbol(const Symbol &name, const core::Sort &sort);
    void _check_function_name(const Symbol &name) const;
    void _check_sort_name(const Symbol &name) const;
    const FunctionBinding &_register_function(FunctionBinding binding);
    const SortBinding &_register_sort(SortBinding binding);
    const FunctionBinding &_define_fun(const DefineFun &syntax);
    const SortBinding &_define_sort(const DefineSort &syntax);
    void _declare_datatypes(const std::vector<SortDeclaration> &sorts,
                            const std::vector<DatatypeDeclaration> &datatypes);
    void _require_bool(const core::Expr &term, const SourceSpan &span) const;
  };

} // namespace termface::smtlib
