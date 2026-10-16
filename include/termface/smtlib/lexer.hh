// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include "termface/smtlib/token.hh"

namespace termface::smtlib {

  //*-- Lexer
  class Lexer {
  public:
    explicit Lexer(std::string text, std::string name = "<input>");
    explicit Lexer(std::shared_ptr<const Source> source);

    //*- methods

    Token next();

  private:
    bool _at_end() const;
    char _peek() const;
    char _advance();
    void _skip_trivia();
    Token _token(TokenKind kind, std::string text, SourcePosition begin) const;
    Token _quoted(SourcePosition begin, char delimiter);
    [[noreturn]] void _error(std::string message, SourcePosition begin) const;

    std::shared_ptr<const Source> _source;
    SourcePosition _position;
  };

} // namespace termface::smtlib
