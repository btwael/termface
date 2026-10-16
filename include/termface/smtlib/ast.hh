// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "termface/smtlib/token.hh"

namespace termface::smtlib {

  //*-- Atoms
  struct Symbol {
    std::string text;
    bool quoted = false;
    SourceSpan span;
  };

  enum class LiteralKind { numeral, decimal, hexadecimal, binary, string };

  struct Literal {
    LiteralKind kind;
    // Numeric literals retain their spelling and precision; strings are decoded.
    std::string text;
    SourceSpan span;
  };

  //*-- Identifier
  using Index = std::variant<Symbol, Literal>;

  struct Identifier {
    Symbol symbol;
    std::vector<Index> indices;
    SourceSpan span;
  };

  //*-- Sort
  struct Sort {
    Identifier identifier;
    std::vector<Sort> arguments;
    SourceSpan span;
  };

  struct QualifiedIdentifier {
    Identifier identifier;
    std::optional<Sort> qualification;
    SourceSpan span;
  };

  //*-- Attributes
  /// Generic syntax is confined to attribute payloads.
  struct SExpr {
    std::variant<Token, std::vector<SExpr>> value;
    SourceSpan span;
  };

  struct Attribute {
    Token keyword;
    std::optional<SExpr> value;
    SourceSpan span;
  };

  //*-- Terms
  struct TermR;
  using Term = std::shared_ptr<const TermR>;

  struct SortedVariable {
    Symbol symbol;
    Sort sort;
    SourceSpan span;
  };

  struct Application {
    QualifiedIdentifier function;
    std::vector<Term> arguments;
  };

  struct Binding {
    Symbol symbol;
    Term value;
    SourceSpan span;
  };

  struct Let {
    std::vector<Binding> bindings;
    Term body;
  };

  enum class BinderKind { forall, exists, lambda };

  struct Binder {
    BinderKind kind;
    std::vector<SortedVariable> variables;
    Term body;
  };

  struct Pattern {
    // An absent symbol denotes a wildcard. Arguments belong to constructor patterns.
    std::optional<Symbol> symbol;
    std::vector<std::optional<Symbol>> arguments;
    SourceSpan span;
  };

  struct MatchCase {
    Pattern pattern;
    Term body;
    SourceSpan span;
  };

  struct Match {
    Term term;
    std::vector<MatchCase> cases;
  };

  struct Annotated {
    Term term;
    std::vector<Attribute> attributes;
  };

  struct TermR {
    std::variant<Literal, QualifiedIdentifier, Application, Let, Binder, Match, Annotated> value;
    SourceSpan span;
  };

  //*-- Declarations
  struct SortDeclaration {
    Symbol symbol;
    Literal arity;
    SourceSpan span;
  };

  struct FunctionDeclaration {
    Symbol symbol;
    std::vector<SortedVariable> parameters;
    Sort result;
    SourceSpan span;
  };

  struct ConstructorDeclaration {
    Symbol symbol;
    std::vector<SortedVariable> selectors;
    SourceSpan span;
  };

  struct DatatypeDeclaration {
    std::vector<Symbol> parameters;
    std::vector<ConstructorDeclaration> constructors;
    SourceSpan span;
  };

  //*-- Commands
  struct Assert {
    Term term;
  };
  struct CheckSat {};
  struct CheckSatAssuming {
    std::vector<Term> assumptions;
  };
  struct DeclareConst {
    Symbol symbol;
    Sort sort;
  };
  struct DeclareFun {
    Symbol symbol;
    std::vector<Sort> arguments;
    Sort result;
  };
  struct DeclareSort {
    Symbol symbol;
    Literal arity;
  };
  struct DeclareSortParameter {
    Symbol symbol;
  };
  struct DefineConst {
    Symbol symbol;
    Sort sort;
    Term value;
  };
  struct DefineFun {
    FunctionDeclaration declaration;
    Term body;
    bool recursive = false;
  };
  struct DefineFunsRec {
    std::vector<FunctionDeclaration> declarations;
    std::vector<Term> bodies;
  };
  struct DefineSort {
    Symbol symbol;
    std::vector<Symbol> parameters;
    Sort sort;
  };
  struct DeclareDatatype {
    Symbol symbol;
    DatatypeDeclaration datatype;
  };
  struct DeclareDatatypes {
    std::vector<SortDeclaration> sorts;
    std::vector<DatatypeDeclaration> datatypes;
  };
  struct Echo {
    Literal text;
  };
  struct Exit {};
  struct GetAssertions {};
  struct GetAssignment {};
  struct GetInfo {
    Token keyword;
  };
  struct GetModel {};
  struct GetOption {
    Token keyword;
  };
  struct GetProof {};
  struct GetUnsatAssumptions {};
  struct GetUnsatCore {};
  struct GetValue {
    std::vector<Term> terms;
  };
  struct Pop {
    Literal levels;
  };
  struct Push {
    Literal levels;
  };
  struct Reset {};
  struct ResetAssertions {};
  struct SetInfo {
    Attribute attribute;
  };
  struct SetLogic {
    Symbol logic;
  };
  struct SetOption {
    Attribute attribute;
  };

  struct Command {
    std::variant<Assert, CheckSat, CheckSatAssuming, DeclareConst, DeclareFun, DeclareSort, DeclareSortParameter,
                 DefineConst, DefineFun, DefineFunsRec, DefineSort, DeclareDatatype, DeclareDatatypes, Echo, Exit,
                 GetAssertions, GetAssignment, GetInfo, GetModel, GetOption, GetProof, GetUnsatAssumptions,
                 GetUnsatCore, GetValue, Pop, Push, Reset, ResetAssertions, SetInfo, SetLogic, SetOption>
            value;
    SourceSpan span;
  };

  //*-- Script
  struct Script {
    std::vector<Command> commands;
    SourceSpan span;
  };

} // namespace termface::smtlib
