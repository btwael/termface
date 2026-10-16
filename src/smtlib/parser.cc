// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/smtlib/parser.hh"

namespace termface::smtlib {
  //*-- Parser
  Parser::Parser(std::string text, std::string name)
      : _lexer(std::move(text), std::move(name)), _current(_lexer.next()) {}

  Parser::Parser(std::shared_ptr<const Source> source) : _lexer(std::move(source)), _current(_lexer.next()) {}

  Token Parser::_take() {
    _previous = std::move(_current);
    _current = _lexer.next();
    return _previous;
  }

  Token Parser::_expect(TokenKind kind, const std::string &description) {
    if(_current.kind != kind) { _error("expected " + description); }
    return _take();
  }

  bool Parser::_accept(TokenKind kind) {
    if(_current.kind != kind) { return false; }
    _take();
    return true;
  }

  bool Parser::_reserved(std::string_view text) const {
    return _current.kind == TokenKind::reserved && _current.text == text;
  }

  SourceSpan Parser::_span(const SourceSpan &begin) const { return {begin.source, begin.begin, _previous.span.end}; }

  void Parser::_error(const std::string &message) const { throw SyntaxError(message, _current.span); }

  void Parser::expect_end() const {
    if(!at_end()) { _error("expected end of input"); }
  }

  Symbol Parser::_symbol() {
    if(_current.kind != TokenKind::symbol && _current.kind != TokenKind::quoted_symbol) { _error("expected a symbol"); }
    auto token = _take();
    return {std::move(token.text), token.kind == TokenKind::quoted_symbol, token.span};
  }

  Literal Parser::_literal() {
    LiteralKind kind;
    switch(_current.kind) {
      case TokenKind::numeral:
        kind = LiteralKind::numeral;
        break;
      case TokenKind::decimal:
        kind = LiteralKind::decimal;
        break;
      case TokenKind::hexadecimal:
        kind = LiteralKind::hexadecimal;
        break;
      case TokenKind::binary:
        kind = LiteralKind::binary;
        break;
      case TokenKind::string:
        kind = LiteralKind::string;
        break;
      default:
        _error("expected a literal");
    }
    auto token = _take();
    return {kind, std::move(token.text), token.span};
  }

  Literal Parser::_numeral() {
    if(_current.kind != TokenKind::numeral) { _error("expected a numeral"); }
    return _literal();
  }

  Identifier Parser::_indexed_identifier(const SourceSpan &begin) {
    if(!_reserved("_")) { _error("expected '_' in indexed identifier"); }
    _take();
    auto symbol = _symbol();
    std::vector<Index> indices;
    do {
      if(_current.kind == TokenKind::numeral) {
        indices.emplace_back(_literal());
      } else {
        indices.emplace_back(_symbol());
      }
    } while(_current.kind != TokenKind::right_parenthesis);
    _take();
    return {std::move(symbol), std::move(indices), _span(begin)};
  }

  Identifier Parser::parse_identifier() {
    auto begin = _current.span;
    if(_accept(TokenKind::left_parenthesis)) { return _indexed_identifier(begin); }
    auto symbol = _symbol();
    return {std::move(symbol), {}, _span(begin)};
  }

  Sort Parser::parse_sort() {
    auto begin = _current.span;
    if(!_accept(TokenKind::left_parenthesis)) { return {parse_identifier(), {}, _span(begin)}; }
    if(_reserved("_")) { return {_indexed_identifier(begin), {}, _span(begin)}; }
    auto identifier = parse_identifier();
    std::vector<Sort> arguments;
    do { arguments.push_back(parse_sort()); } while(_current.kind != TokenKind::right_parenthesis);
    _take();
    return {std::move(identifier), std::move(arguments), _span(begin)};
  }

  QualifiedIdentifier Parser::_qualified_identifier_body(const SourceSpan &begin) {
    if(_reserved("_")) { return {_indexed_identifier(begin), std::nullopt, _span(begin)}; }
    if(!_reserved("as")) { _error("expected '_' or 'as' in qualified identifier"); }
    _take();
    auto identifier = parse_identifier();
    auto sort = parse_sort();
    _expect(TokenKind::right_parenthesis, "')'");
    return {std::move(identifier), std::move(sort), _span(begin)};
  }

  QualifiedIdentifier Parser::_qualified_identifier() {
    auto begin = _current.span;
    if(_accept(TokenKind::left_parenthesis)) { return _qualified_identifier_body(begin); }
    return {parse_identifier(), std::nullopt, _span(begin)};
  }

  SortedVariable Parser::_sorted_variable() {
    auto begin = _expect(TokenKind::left_parenthesis, "'('").span;
    auto symbol = _symbol();
    auto sort = parse_sort();
    _expect(TokenKind::right_parenthesis, "')'");
    return {std::move(symbol), std::move(sort), _span(begin)};
  }

  Pattern Parser::_pattern() {
    auto begin = _current.span;
    auto read_symbol = [&]() -> std::optional<Symbol> {
      if(_reserved("_")) {
        _take();
        return std::nullopt;
      }
      return _symbol();
    };
    if(!_accept(TokenKind::left_parenthesis)) { return {read_symbol(), {}, _span(begin)}; }
    auto symbol = _symbol();
    std::vector<std::optional<Symbol>> arguments;
    do { arguments.push_back(read_symbol()); } while(_current.kind != TokenKind::right_parenthesis);
    _take();
    return {std::move(symbol), std::move(arguments), _span(begin)};
  }

  SExpr Parser::_s_expr() {
    auto begin = _current.span;
    if(_current.kind == TokenKind::left_parenthesis) {
      auto values = _list([&] { return _s_expr(); });
      return {std::move(values), _span(begin)};
    }
    if(at_end() || _current.kind == TokenKind::right_parenthesis) { _error("expected an s-expression"); }
    auto token = _take();
    return {std::move(token), _span(begin)};
  }

  Attribute Parser::parse_attribute() {
    auto keyword = _expect(TokenKind::keyword, "an attribute keyword");
    std::optional<SExpr> value;
    if(is_literal(_current.kind) || _current.kind == TokenKind::symbol || _current.kind == TokenKind::quoted_symbol ||
       _current.kind == TokenKind::left_parenthesis) {
      value = _s_expr();
    }
    auto span = _span(keyword.span);
    return {std::move(keyword), std::move(value), std::move(span)};
  }

  Term Parser::parse_term() {
    auto begin = _current.span;
    auto node = std::make_shared<TermR>();
    if(is_literal(_current.kind)) {
      node->value = _literal();
    } else if(!_accept(TokenKind::left_parenthesis)) {
      node->value = _qualified_identifier();
    } else if(_reserved("_") || _reserved("as")) {
      node->value = _qualified_identifier_body(begin);
    } else {
      if(_reserved("let")) {
        _take();
        auto bindings = _list(
                [&] {
                  auto start = _expect(TokenKind::left_parenthesis, "'('").span;
                  auto symbol = _symbol();
                  auto value = parse_term();
                  _expect(TokenKind::right_parenthesis, "')'");
                  return Binding{std::move(symbol), std::move(value), _span(start)};
                },
                true);
        node->value = Let{std::move(bindings), parse_term()};
      } else if(_reserved("forall") || _reserved("exists") || _reserved("lambda")) {
        auto name = _take().text;
        auto kind = name == "forall" ? BinderKind::forall : name == "exists" ? BinderKind::exists : BinderKind::lambda;
        auto variables = _list([&] { return _sorted_variable(); }, true);
        node->value = Binder{kind, std::move(variables), parse_term()};
      } else if(_reserved("match")) {
        _take();
        auto term = parse_term();
        auto cases = _list(
                [&] {
                  auto start = _expect(TokenKind::left_parenthesis, "'('").span;
                  auto pattern = _pattern();
                  auto body = parse_term();
                  _expect(TokenKind::right_parenthesis, "')'");
                  return MatchCase{std::move(pattern), std::move(body), _span(start)};
                },
                true);
        node->value = Match{std::move(term), std::move(cases)};
      } else if(_reserved("!")) {
        _take();
        auto term = parse_term();
        std::vector<Attribute> attributes;
        do { attributes.push_back(parse_attribute()); } while(_current.kind != TokenKind::right_parenthesis);
        node->value = Annotated{std::move(term), std::move(attributes)};
      } else {
        auto function = _qualified_identifier();
        std::vector<Term> arguments;
        do { arguments.push_back(parse_term()); } while(_current.kind != TokenKind::right_parenthesis);
        node->value = Application{std::move(function), std::move(arguments)};
      }
      _expect(TokenKind::right_parenthesis, "')'");
    }
    node->span = _span(begin);
    return node;
  }

  FunctionDeclaration Parser::_function_declaration() {
    auto begin = _current.span;
    auto symbol = _symbol();
    auto parameters = _list([&] { return _sorted_variable(); });
    auto result = parse_sort();
    return {std::move(symbol), std::move(parameters), std::move(result), _span(begin)};
  }

  DatatypeDeclaration Parser::_datatype_declaration() {
    auto begin = _expect(TokenKind::left_parenthesis, "'('").span;
    std::vector<Symbol> parameters;
    bool parametric = _reserved("par");
    if(parametric) {
      _take();
      parameters = _list([&] { return _symbol(); }, true);
      _expect(TokenKind::left_parenthesis, "'('");
    }
    std::vector<ConstructorDeclaration> constructors;
    do {
      auto start = _expect(TokenKind::left_parenthesis, "a datatype constructor").span;
      auto symbol = _symbol();
      std::vector<SortedVariable> selectors;
      while(_current.kind == TokenKind::left_parenthesis) { selectors.push_back(_sorted_variable()); }
      _expect(TokenKind::right_parenthesis, "')'");
      constructors.push_back({std::move(symbol), std::move(selectors), _span(start)});
    } while(_current.kind != TokenKind::right_parenthesis);
    _take();
    if(parametric) { _expect(TokenKind::right_parenthesis, "')'"); }
    return {std::move(parameters), std::move(constructors), _span(begin)};
  }

  std::optional<Command> Parser::next_command() {
    if(at_end()) { return std::nullopt; }
    auto begin = _expect(TokenKind::left_parenthesis, "'(' before command").span;
    if(_current.kind != TokenKind::reserved && _current.kind != TokenKind::symbol) {
      _error("expected a command name");
    }
    auto name = _take();
    Command command;
    if(name.text == "assert") {
      command.value = Assert{parse_term()};
    } else if(name.text == "check-sat") {
      command.value = CheckSat{};
    } else if(name.text == "check-sat-assuming") {
      command.value = CheckSatAssuming{_list([&] { return parse_term(); })};
    } else if(name.text == "declare-const") {
      command.value = DeclareConst{_symbol(), parse_sort()};
    } else if(name.text == "declare-fun") {
      auto symbol = _symbol();
      auto arguments = _list([&] { return parse_sort(); });
      command.value = DeclareFun{std::move(symbol), std::move(arguments), parse_sort()};
    } else if(name.text == "declare-sort") {
      command.value = DeclareSort{_symbol(), _numeral()};
    } else if(name.text == "declare-sort-parameter") {
      command.value = DeclareSortParameter{_symbol()};
    } else if(name.text == "define-const") {
      command.value = DefineConst{_symbol(), parse_sort(), parse_term()};
    } else if(name.text == "define-fun" || name.text == "define-fun-rec") {
      command.value = DefineFun{_function_declaration(), parse_term(), name.text == "define-fun-rec"};
    } else if(name.text == "define-funs-rec") {
      auto declarations = _list(
              [&] {
                auto start = _expect(TokenKind::left_parenthesis, "'('").span;
                auto declaration = _function_declaration();
                _expect(TokenKind::right_parenthesis, "')'");
                declaration.span = _span(start);
                return declaration;
              },
              true);
      auto bodies = _list([&] { return parse_term(); }, true);
      if(declarations.size() != bodies.size()) { _error("function declarations and bodies must have equal lengths"); }
      command.value = DefineFunsRec{std::move(declarations), std::move(bodies)};
    } else if(name.text == "define-sort") {
      auto symbol = _symbol();
      auto parameters = _list([&] { return _symbol(); });
      command.value = DefineSort{std::move(symbol), std::move(parameters), parse_sort()};
    } else if(name.text == "declare-datatype") {
      command.value = DeclareDatatype{_symbol(), _datatype_declaration()};
    } else if(name.text == "declare-datatypes") {
      auto sorts = _list(
              [&] {
                auto start = _expect(TokenKind::left_parenthesis, "'('").span;
                auto symbol = _symbol();
                auto arity = _numeral();
                _expect(TokenKind::right_parenthesis, "')'");
                return SortDeclaration{std::move(symbol), std::move(arity), _span(start)};
              },
              true);
      auto datatypes = _list([&] { return _datatype_declaration(); }, true);
      if(sorts.size() != datatypes.size()) { _error("sort and datatype declarations must have equal lengths"); }
      command.value = DeclareDatatypes{std::move(sorts), std::move(datatypes)};
    } else if(name.text == "echo") {
      if(_current.kind != TokenKind::string) { _error("expected a string"); }
      command.value = Echo{_literal()};
    } else if(name.text == "exit") {
      command.value = Exit{};
    } else if(name.text == "get-assertions") {
      command.value = GetAssertions{};
    } else if(name.text == "get-assignment") {
      command.value = GetAssignment{};
    } else if(name.text == "get-info") {
      command.value = GetInfo{_expect(TokenKind::keyword, "an info keyword")};
    } else if(name.text == "get-model") {
      command.value = GetModel{};
    } else if(name.text == "get-option") {
      command.value = GetOption{_expect(TokenKind::keyword, "an option keyword")};
    } else if(name.text == "get-proof") {
      command.value = GetProof{};
    } else if(name.text == "get-unsat-assumptions") {
      command.value = GetUnsatAssumptions{};
    } else if(name.text == "get-unsat-core") {
      command.value = GetUnsatCore{};
    } else if(name.text == "get-value") {
      command.value = GetValue{_list([&] { return parse_term(); }, true)};
    } else if(name.text == "pop") {
      command.value = Pop{_numeral()};
    } else if(name.text == "push") {
      command.value = Push{_numeral()};
    } else if(name.text == "reset") {
      command.value = Reset{};
    } else if(name.text == "reset-assertions") {
      command.value = ResetAssertions{};
    } else if(name.text == "set-info") {
      command.value = SetInfo{parse_attribute()};
    } else if(name.text == "set-logic") {
      command.value = SetLogic{_symbol()};
    } else if(name.text == "set-option") {
      command.value = SetOption{parse_attribute()};
    } else {
      throw SyntaxError("unsupported command '" + name.text + "'", name.span);
    }
    _expect(TokenKind::right_parenthesis, "')' after command");
    command.span = _span(begin);
    return command;
  }

  Script Parser::parse_script() {
    auto begin = _current.span;
    std::vector<Command> commands;
    while(auto command = next_command()) { commands.push_back(std::move(*command)); }
    return {std::move(commands), {begin.source, begin.begin, _current.span.end}};
  }

  Script parse_script(std::string text, std::string name) {
    return Parser(std::move(text), std::move(name)).parse_script();
  }

  Term parse_term(std::string text, std::string name) {
    Parser parser(std::move(text), std::move(name));
    auto term = parser.parse_term();
    parser.expect_end();
    return term;
  }

  Sort parse_sort(std::string text, std::string name) {
    Parser parser(std::move(text), std::move(name));
    auto sort = parser.parse_sort();
    parser.expect_end();
    return sort;
  }

} // namespace termface::smtlib
