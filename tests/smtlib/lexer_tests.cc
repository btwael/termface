// SPDX-License-Identifier: MIT

#include <gtest/gtest.h>

#include <vector>

#include "termface/smtlib/lexer.hh"

namespace termface::smtlib {
  namespace {

    TEST(SmtlibLexer, RecognizesTokenKinds) {
      Lexer lexer("( let p |a b| :named 42 0.001 #x00Af #b0011 \"text\" )");
      const std::vector<TokenKind> kinds = {
              TokenKind::left_parenthesis, TokenKind::reserved,          TokenKind::symbol,
              TokenKind::quoted_symbol,    TokenKind::keyword,           TokenKind::numeral,
              TokenKind::decimal,          TokenKind::hexadecimal,       TokenKind::binary,
              TokenKind::string,           TokenKind::right_parenthesis, TokenKind::end};
      for(auto kind: kinds) { EXPECT_EQ(lexer.next().kind, kind); }
      EXPECT_EQ(lexer.next().kind, TokenKind::end);
    }

    TEST(SmtlibLexer, TreatsCommandNamesAsSymbols) {
      Lexer lexer("assert check-sat exit push set-logic");

      for(int i = 0; i < 5; ++i) { EXPECT_EQ(lexer.next().kind, TokenKind::symbol); }
      EXPECT_EQ(lexer.next().kind, TokenKind::end);
    }

    TEST(SmtlibLexer, PreservesNumericSpellingAndSymbolQuoting) {
      Lexer lexer("99999999999999999999999999999 12.000 #x00AF #b0001 |assert| -1");
      EXPECT_EQ(lexer.next().text, "99999999999999999999999999999");
      EXPECT_EQ(lexer.next().text, "12.000");
      EXPECT_EQ(lexer.next().text, "#x00AF");
      EXPECT_EQ(lexer.next().text, "#b0001");
      auto symbol = lexer.next();
      EXPECT_EQ(symbol.kind, TokenKind::quoted_symbol);
      EXPECT_EQ(symbol.text, "assert");
      EXPECT_EQ(symbol.span.text(), "|assert|");
      symbol = lexer.next();
      EXPECT_EQ(symbol.kind, TokenKind::symbol);
      EXPECT_EQ(symbol.text, "-1");
    }

    TEST(SmtlibLexer, DecodesDoubledQuotesWithoutCStyleEscapes) {
      Lexer lexer(R"smt("She said ""hi""; (ok)\n" |; () x| "")smt");
      EXPECT_EQ(lexer.next().text, "She said \"hi\"; (ok)\\n");
      EXPECT_EQ(lexer.next().text, "; () x");
      EXPECT_EQ(lexer.next().text, "");
    }

    TEST(SmtlibLexer, TracksLocationsAcrossCommentsAndLineEndings) {
      Lexer lexer("; first\r\n\t(assert\n  true)\r; last", "example.smt2");
      auto token = lexer.next();
      EXPECT_EQ(token.span.begin.line, 2);
      EXPECT_EQ(token.span.begin.column, 2);
      EXPECT_EQ(token.span.begin.offset, 10);
      EXPECT_EQ(token.span.source->name, "example.smt2");
      lexer.next();
      token = lexer.next();
      EXPECT_EQ(token.text, "true");
      EXPECT_EQ(token.span.begin.line, 3);
      EXPECT_EQ(token.span.begin.column, 3);
      EXPECT_EQ(token.span.end.column, 7);
      lexer.next();
      EXPECT_EQ(lexer.next().kind, TokenKind::end);
    }

    TEST(SmtlibLexer, RejectsMalformedTokens) {
      for(const auto &text: {"01", "00.2", "1.", "1.2.3", "12abc", "#b", "#b102", "#xGH", "#q1", ":", ":123", ":let",
                             "abc,def", "|a\\b|", "|unfinished", "\"unfinished"}) {
        SCOPED_TRACE(text);
        EXPECT_THROW(Lexer(text).next(), SyntaxError);
      }
      EXPECT_THROW(Lexer(std::string(1, '\0')).next(), SyntaxError);
      EXPECT_THROW(Lexer("\"" + std::string(1, '\1') + "\"").next(), SyntaxError);
    }

    TEST(SmtlibLexer, RetainsSourceAfterLexerDestruction) {
      Token token = Lexer("|name|", "owned.smt2").next();
      EXPECT_EQ(token.span.text(), "|name|");
      EXPECT_EQ(token.span.source->name, "owned.smt2");
      EXPECT_THROW(Lexer(std::shared_ptr<const Source>{}), std::invalid_argument);
    }

  } // namespace
} // namespace termface::smtlib
