// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/smtlib/printer.hh"

#include <sstream>
#include <type_traits>

namespace termface::smtlib {

  //*-- Printer
  void Printer::_print_string(const std::string &text) {
    _out << '"';
    for(char c: text) {
      if(c == '"') { _out << '"'; }
      _out << c;
    }
    _out << '"';
  }

  void Printer::print(const Symbol &symbol) {
    if(symbol.quoted) { _out << '|'; }
    _out << symbol.text;
    if(symbol.quoted) { _out << '|'; }
  }

  void Printer::print(const Literal &literal) {
    if(literal.kind == LiteralKind::string) {
      _print_string(literal.text);
    } else {
      _out << literal.text;
    }
  }

  void Printer::_print_token(const Token &token) {
    if(token.kind == TokenKind::string) {
      _print_string(token.text);
    } else if(token.kind == TokenKind::quoted_symbol) {
      _out << '|' << token.text << '|';
    } else {
      _out << token.text;
    }
  }

  void Printer::print(const Identifier &identifier) {
    if(!identifier.indices.empty()) { _out << "(_ "; }
    print(identifier.symbol);
    for(const auto &index: identifier.indices) {
      _out << ' ';
      std::visit([&](const auto &value) { print(value); }, index);
    }
    if(!identifier.indices.empty()) { _out << ')'; }
  }

  void Printer::print(const Sort &sort) {
    if(!sort.arguments.empty()) { _out << '('; }
    print(sort.identifier);
    for(const auto &argument: sort.arguments) {
      _out << ' ';
      print(argument);
    }
    if(!sort.arguments.empty()) { _out << ')'; }
  }

  void Printer::print(const QualifiedIdentifier &identifier) {
    if(identifier.qualification) { _out << "(as "; }
    print(identifier.identifier);
    if(identifier.qualification) {
      _out << ' ';
      print(*identifier.qualification);
      _out << ')';
    }
  }

  void Printer::print(const SExpr &expr) {
    if(auto token = std::get_if<Token>(&expr.value)) {
      _print_token(*token);
    } else {
      _list(std::get<std::vector<SExpr>>(expr.value), [&](const auto &value) { print(value); });
    }
  }

  void Printer::print(const Attribute &attribute) {
    _print_token(attribute.keyword);
    if(attribute.value) {
      _out << ' ';
      print(*attribute.value);
    }
  }

  void Printer::_print_variable(const SortedVariable &variable) {
    _out << '(';
    print(variable.symbol);
    _out << ' ';
    print(variable.sort);
    _out << ')';
  }

  void Printer::_print_pattern(const Pattern &pattern) {
    if(!pattern.arguments.empty()) { _out << '('; }
    if(pattern.symbol) {
      print(*pattern.symbol);
    } else {
      _out << '_';
    }
    for(const auto &argument: pattern.arguments) {
      _out << ' ';
      if(argument) {
        print(*argument);
      } else {
        _out << '_';
      }
    }
    if(!pattern.arguments.empty()) { _out << ')'; }
  }

  void Printer::print(const Term &term) {
    if(!term) { throw std::invalid_argument("term is null"); }
    std::visit(
            [&](const auto &node) {
              using T = std::decay_t<decltype(node)>;
              if constexpr(std::is_same_v<T, Literal> || std::is_same_v<T, QualifiedIdentifier>) {
                print(node);
              } else if constexpr(std::is_same_v<T, Application>) {
                _out << '(';
                print(node.function);
                for(const auto &argument: node.arguments) {
                  _out << ' ';
                  print(argument);
                }
                _out << ')';
              } else if constexpr(std::is_same_v<T, Let>) {
                _out << "(let ";
                _list(node.bindings, [&](const Binding &binding) {
                  _out << '(';
                  print(binding.symbol);
                  _out << ' ';
                  print(binding.value);
                  _out << ')';
                });
                _out << ' ';
                print(node.body);
                _out << ')';
              } else if constexpr(std::is_same_v<T, Binder>) {
                _out << '('
                     << (node.kind == BinderKind::forall   ? "forall"
                         : node.kind == BinderKind::exists ? "exists"
                                                           : "lambda")
                     << ' ';
                _list(node.variables, [&](const auto &variable) { _print_variable(variable); });
                _out << ' ';
                print(node.body);
                _out << ')';
              } else if constexpr(std::is_same_v<T, Match>) {
                _out << "(match ";
                print(node.term);
                _out << ' ';
                _list(node.cases, [&](const MatchCase &match_case) {
                  _out << '(';
                  _print_pattern(match_case.pattern);
                  _out << ' ';
                  print(match_case.body);
                  _out << ')';
                });
                _out << ')';
              } else if constexpr(std::is_same_v<T, Annotated>) {
                _out << "(! ";
                print(node.term);
                for(const auto &attribute: node.attributes) {
                  _out << ' ';
                  print(attribute);
                }
                _out << ')';
              }
            },
            term->value);
  }

  void Printer::_print_function(const FunctionDeclaration &declaration) {
    print(declaration.symbol);
    _out << ' ';
    _list(declaration.parameters, [&](const auto &parameter) { _print_variable(parameter); });
    _out << ' ';
    print(declaration.result);
  }

  void Printer::_print_datatype(const DatatypeDeclaration &declaration) {
    if(!declaration.parameters.empty()) {
      _out << "(par ";
      _list(declaration.parameters, [&](const auto &parameter) { print(parameter); });
      _out << ' ';
    }
    _list(declaration.constructors, [&](const ConstructorDeclaration &constructor) {
      _out << '(';
      print(constructor.symbol);
      for(const auto &selector: constructor.selectors) {
        _out << ' ';
        _print_variable(selector);
      }
      _out << ')';
    });
    if(!declaration.parameters.empty()) { _out << ')'; }
  }

  void Printer::print(const Command &command) {
    _out << '(';
    std::visit(
            [&](const auto &node) {
              using T = std::decay_t<decltype(node)>;
              if constexpr(std::is_same_v<T, Assert>) {
                _out << "assert ";
                print(node.term);
              } else if constexpr(std::is_same_v<T, CheckSat>) {
                _out << "check-sat";
              } else if constexpr(std::is_same_v<T, CheckSatAssuming>) {
                _out << "check-sat-assuming ";
                _list(node.assumptions, [&](const auto &term) { print(term); });
              } else if constexpr(std::is_same_v<T, DeclareConst>) {
                _out << "declare-const ";
                print(node.symbol);
                _out << ' ';
                print(node.sort);
              } else if constexpr(std::is_same_v<T, DeclareFun>) {
                _out << "declare-fun ";
                print(node.symbol);
                _out << ' ';
                _list(node.arguments, [&](const auto &sort) { print(sort); });
                _out << ' ';
                print(node.result);
              } else if constexpr(std::is_same_v<T, DeclareSort>) {
                _out << "declare-sort ";
                print(node.symbol);
                _out << ' ';
                print(node.arity);
              } else if constexpr(std::is_same_v<T, DeclareSortParameter>) {
                _out << "declare-sort-parameter ";
                print(node.symbol);
              } else if constexpr(std::is_same_v<T, DefineConst>) {
                _out << "define-const ";
                print(node.symbol);
                _out << ' ';
                print(node.sort);
                _out << ' ';
                print(node.value);
              } else if constexpr(std::is_same_v<T, DefineFun>) {
                _out << (node.recursive ? "define-fun-rec " : "define-fun ");
                _print_function(node.declaration);
                _out << ' ';
                print(node.body);
              } else if constexpr(std::is_same_v<T, DefineFunsRec>) {
                _out << "define-funs-rec ";
                _list(node.declarations, [&](const auto &declaration) {
                  _out << '(';
                  _print_function(declaration);
                  _out << ')';
                });
                _out << ' ';
                _list(node.bodies, [&](const auto &body) { print(body); });
              } else if constexpr(std::is_same_v<T, DefineSort>) {
                _out << "define-sort ";
                print(node.symbol);
                _out << ' ';
                _list(node.parameters, [&](const auto &parameter) { print(parameter); });
                _out << ' ';
                print(node.sort);
              } else if constexpr(std::is_same_v<T, DeclareDatatype>) {
                _out << "declare-datatype ";
                print(node.symbol);
                _out << ' ';
                _print_datatype(node.datatype);
              } else if constexpr(std::is_same_v<T, DeclareDatatypes>) {
                _out << "declare-datatypes ";
                _list(node.sorts, [&](const SortDeclaration &sort) {
                  _out << '(';
                  print(sort.symbol);
                  _out << ' ';
                  print(sort.arity);
                  _out << ')';
                });
                _out << ' ';
                _list(node.datatypes, [&](const auto &datatype) { _print_datatype(datatype); });
              } else if constexpr(std::is_same_v<T, Echo>) {
                _out << "echo ";
                print(node.text);
              } else if constexpr(std::is_same_v<T, Exit>) {
                _out << "exit";
              } else if constexpr(std::is_same_v<T, GetAssertions>) {
                _out << "get-assertions";
              } else if constexpr(std::is_same_v<T, GetAssignment>) {
                _out << "get-assignment";
              } else if constexpr(std::is_same_v<T, GetInfo>) {
                _out << "get-info ";
                _print_token(node.keyword);
              } else if constexpr(std::is_same_v<T, GetModel>) {
                _out << "get-model";
              } else if constexpr(std::is_same_v<T, GetOption>) {
                _out << "get-option ";
                _print_token(node.keyword);
              } else if constexpr(std::is_same_v<T, GetProof>) {
                _out << "get-proof";
              } else if constexpr(std::is_same_v<T, GetUnsatAssumptions>) {
                _out << "get-unsat-assumptions";
              } else if constexpr(std::is_same_v<T, GetUnsatCore>) {
                _out << "get-unsat-core";
              } else if constexpr(std::is_same_v<T, GetValue>) {
                _out << "get-value ";
                _list(node.terms, [&](const auto &term) { print(term); });
              } else if constexpr(std::is_same_v<T, Pop>) {
                _out << "pop ";
                print(node.levels);
              } else if constexpr(std::is_same_v<T, Push>) {
                _out << "push ";
                print(node.levels);
              } else if constexpr(std::is_same_v<T, Reset>) {
                _out << "reset";
              } else if constexpr(std::is_same_v<T, ResetAssertions>) {
                _out << "reset-assertions";
              } else if constexpr(std::is_same_v<T, SetInfo>) {
                _out << "set-info ";
                print(node.attribute);
              } else if constexpr(std::is_same_v<T, SetLogic>) {
                _out << "set-logic ";
                print(node.logic);
              } else if constexpr(std::is_same_v<T, SetOption>) {
                _out << "set-option ";
                print(node.attribute);
              }
            },
            command.value);
    _out << ')';
  }

  void Printer::print(const Script &script) {
    for(const auto &command: script.commands) {
      print(command);
      _out << '\n';
    }
  }

  namespace {

    template<typename T>
    std::string _print_to_string(const T &value) {
      std::ostringstream out;
      Printer(out).print(value);
      return out.str();
    }

  } // namespace

  std::string to_string(const Script &script) { return _print_to_string(script); }
  std::string to_string(const Command &command) { return _print_to_string(command); }
  std::string to_string(const Term &term) { return _print_to_string(term); }
  std::string to_string(const Sort &sort) { return _print_to_string(sort); }

} // namespace termface::smtlib
