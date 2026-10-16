// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/smtlib/lexer.hh"

#include <algorithm>

namespace termface::smtlib {
  namespace {

    bool _is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
    bool _is_digit(char c) { return c >= '0' && c <= '9'; }
    bool _is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

    bool _is_symbol_start(char c) {
      return _is_letter(c) || std::string_view("+-/*=%?!.$_~&^<>@").find(c) != std::string_view::npos;
    }

    bool _is_symbol_char(char c) { return _is_symbol_start(c) || _is_digit(c); }

    bool _is_delimiter(char c) { return _is_space(c) || c == '(' || c == ')' || c == ';' || c == '"' || c == '|'; }

  } // namespace

  //*-- Lexer
  Lexer::Lexer(std::string text, std::string name)
      : Lexer(std::make_shared<Source>(Source{std::move(text), std::move(name)})) {}

  Lexer::Lexer(std::shared_ptr<const Source> source) : _source(std::move(source)) {
    if(!_source) { throw std::invalid_argument("source is null"); }
  }

  bool Lexer::_at_end() const { return _position.offset == _source->text.size(); }
  char Lexer::_peek() const { return _at_end() ? '\0' : _source->text[_position.offset]; }

  char Lexer::_advance() {
    char c = _source->text[_position.offset++];
    if(c == '\r' || (c == '\n' && (_position.offset < 2 || _source->text[_position.offset - 2] != '\r'))) {
      ++_position.line;
      _position.column = 1;
    } else if(c != '\n') {
      ++_position.column;
    }
    return c;
  }

  void Lexer::_skip_trivia() {
    while(!_at_end()) {
      if(_is_space(_peek())) {
        _advance();
      } else if(_peek() == ';') {
        while(!_at_end() && _peek() != '\n' && _peek() != '\r') { _advance(); }
      } else {
        break;
      }
    }
  }

  Token Lexer::_token(TokenKind kind, std::string text, SourcePosition begin) const {
    return {kind, std::move(text), {_source, begin, _position}};
  }

  void Lexer::_error(std::string message, SourcePosition begin) const {
    throw SyntaxError(std::move(message), {_source, begin, _position});
  }

  Token Lexer::_quoted(SourcePosition begin, char delimiter) {
    _advance();
    std::string text;
    while(!_at_end()) {
      char c = _advance();
      if(c == delimiter) {
        if(delimiter == '"' && _peek() == '"') {
          _advance();
          text += '"';
          continue;
        }
        return _token(delimiter == '"' ? TokenKind::string : TokenKind::quoted_symbol, std::move(text), begin);
      }
      if(delimiter == '|' && c == '\\') { _error("backslash is not allowed in a quoted symbol", begin); }
      if(static_cast<unsigned char>(c) < 32 && !_is_space(c)) { _error("invalid control character", begin); }
      if(c == 127) { _error("invalid control character", begin); }
      text += c;
    }
    _error(delimiter == '"' ? "unterminated string" : "unterminated quoted symbol", begin);
  }

  Token Lexer::next() {
    _skip_trivia();
    auto begin = _position;
    if(_at_end()) { return _token(TokenKind::end, {}, begin); }
    char c = _peek();
    if(c == '(' || c == ')') {
      _advance();
      return _token(c == '(' ? TokenKind::left_parenthesis : TokenKind::right_parenthesis, std::string(1, c), begin);
    }
    if(c == '"' || c == '|') { return _quoted(begin, c); }

    std::string text;
    while(!_at_end() && !_is_delimiter(_peek())) { text += _advance(); }
    if(c == ':') {
      auto name = std::string_view(text).substr(1);
      if(name.empty() || !_is_symbol_start(name.front()) || !std::ranges::all_of(name, _is_symbol_char) ||
         is_reserved_word(name)) {
        _error("invalid keyword", begin);
      }
      return _token(TokenKind::keyword, std::move(text), begin);
    }
    if(c == '#') {
      if(text.size() < 3 || (text[1] != 'b' && text[1] != 'x')) { _error("invalid bit-vector literal", begin); }
      bool binary = text[1] == 'b';
      for(char digit: std::string_view(text).substr(2)) {
        bool valid = binary ? digit == '0' || digit == '1'
                            : _is_digit(digit) || (digit >= 'a' && digit <= 'f') || (digit >= 'A' && digit <= 'F');
        if(!valid) { _error("invalid bit-vector digit", begin); }
      }
      return _token(binary ? TokenKind::binary : TokenKind::hexadecimal, std::move(text), begin);
    }
    if(_is_digit(c)) {
      auto point = text.find('.');
      auto integer = std::string_view(text).substr(0, point);
      if((integer.size() > 1 && integer.front() == '0') || !std::ranges::all_of(integer, _is_digit)) {
        _error("invalid numeral", begin);
      }
      if(point != std::string::npos) {
        auto fraction = std::string_view(text).substr(point + 1);
        if(fraction.empty() || !std::ranges::all_of(fraction, _is_digit)) { _error("invalid decimal", begin); }
      }
      return _token(point == std::string::npos ? TokenKind::numeral : TokenKind::decimal, std::move(text), begin);
    }
    if(!_is_symbol_start(c) || !std::ranges::all_of(text, _is_symbol_char)) { _error("invalid symbol", begin); }
    auto kind = is_reserved_word(text) ? TokenKind::reserved : TokenKind::symbol;
    return _token(kind, std::move(text), begin);
  }

} // namespace termface::smtlib
