// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <string>
#include <string_view>

#include "termface/smtlib/source.hh"

namespace termface::smtlib {

  //*-- TokenKind
  enum class TokenKind {
    left_parenthesis,
    right_parenthesis,
    symbol,
    quoted_symbol,
    reserved,
    keyword,
    numeral,
    decimal,
    hexadecimal,
    binary,
    string,
    end
  };

  //*-- Token
  struct Token {
    TokenKind kind = TokenKind::end;
    // Strings and quoted symbols are decoded; other tokens keep their exact spelling.
    std::string text;
    SourceSpan span;
  };

  bool is_reserved_word(std::string_view text);
  bool is_literal(TokenKind kind);

} // namespace termface::smtlib
