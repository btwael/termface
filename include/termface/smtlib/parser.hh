// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include "termface/smtlib/ast.hh"
#include "termface/smtlib/lexer.hh"

namespace termface::smtlib {

  //*-- Parser
  class Parser {
  public:
    explicit Parser(std::string text, std::string name = "<input>");
    explicit Parser(std::shared_ptr<const Source> source);

    //*- methods

    Script parse_script();
    std::optional<Command> next_command();
    // These entry points consume one node. Free functions below require end-of-input.
    Term parse_term();
    Sort parse_sort();
    Identifier parse_identifier();
    Attribute parse_attribute();
    bool at_end() const { return _current.kind == TokenKind::end; }
    void expect_end() const;

  private:
    Token _take();
    Token _expect(TokenKind kind, const std::string &description);
    bool _accept(TokenKind kind);
    bool _reserved(std::string_view text) const;
    SourceSpan _span(const SourceSpan &begin) const;
    [[noreturn]] void _error(const std::string &message) const;

    Symbol _symbol();
    Literal _literal();
    Literal _numeral();
    Identifier _indexed_identifier(const SourceSpan &begin);
    QualifiedIdentifier _qualified_identifier();
    QualifiedIdentifier _qualified_identifier_body(const SourceSpan &begin);
    SortedVariable _sorted_variable();
    Pattern _pattern();
    SExpr _s_expr();
    FunctionDeclaration _function_declaration();
    DatatypeDeclaration _datatype_declaration();

    template<typename F>
    auto _list(F read, bool nonempty = false) {
      _expect(TokenKind::left_parenthesis, "'('");
      std::vector<decltype(read())> values;
      if(nonempty && _current.kind == TokenKind::right_parenthesis) { _error("expected a nonempty list"); }
      while(_current.kind != TokenKind::right_parenthesis) {
        if(at_end()) { _error("expected ')' before end of input"); }
        values.push_back(read());
      }
      _take();
      return values;
    }

    Lexer _lexer;
    Token _current;
    Token _previous;
  };

  Script parse_script(std::string text, std::string name = "<input>");
  Term parse_term(std::string text, std::string name = "<input>");
  Sort parse_sort(std::string text, std::string name = "<input>");

} // namespace termface::smtlib
