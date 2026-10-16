// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/smtlib/token.hh"

#include <algorithm>
#include <array>

namespace termface::smtlib {

  bool is_reserved_word(std::string_view text) {
    static constexpr std::string_view words[] = {"BINARY",
                                                 "DECIMAL",
                                                 "HEXADECIMAL",
                                                 "NUMERAL",
                                                 "STRING",
                                                 "_",
                                                 "!",
                                                 "as",
                                                 "lambda",
                                                 "let",
                                                 "exists",
                                                 "forall",
                                                 "match",
                                                 "par"};
    return std::ranges::find(words, text) != std::end(words);
  }

  bool is_literal(TokenKind kind) {
    return kind == TokenKind::numeral || kind == TokenKind::decimal || kind == TokenKind::hexadecimal ||
           kind == TokenKind::binary || kind == TokenKind::string;
  }

} // namespace termface::smtlib
