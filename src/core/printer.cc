// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/printer.hh"

#include <ostream>
#include <sstream>
#include <stdexcept>

namespace termface::core {

  //*-- Printer
  void Printer::print(const Expr &expr) {
    if(!expr) { throw std::invalid_argument("expression is null"); }
    expr->accept(*this);
  }

  void Printer::print(const Sort &sort) {
    if(!sort) { throw std::invalid_argument("sort is null"); }
    sort->accept(*this);
  }

  void Printer::visit(const Constant &expr) { _out << expr.name(); }

  void Printer::visit(const Literal &expr) { _out << expr.value()->to_string(); }

  void Printer::visit(const OpAppExpr &expr) {
    _out << "(" << expr.$operator()->name();
    _print_arguments(expr.arguments());
  }

  void Printer::visit(const UFAppExpr &expr) {
    if(expr.arguments().empty()) {
      print(expr.uf());
      return;
    }

    _out << "(";
    print(expr.uf());
    _print_arguments(expr.arguments());
  }

  void Printer::visit(const QuantifiedExpr &expr) {
    const char *quantifier = expr.quantifier() == Quantifier::forall ? "forall" : "exists";
    _out << "(" << quantifier << " (";
    const auto &variables = expr.variables();
    for(std::size_t i = 0; i < variables.size(); i++) {
      if(i > 0) { _out << " "; }
      _print_variable_binding(variables.at(i));
    }
    _out << ") ";
    print(expr.formula());
    _out << ")";
  }

  void Printer::visit(const ExprR &) { throw std::logic_error("unsupported expression kind for printing"); }

  void Printer::visit(const BoolSort &) { _out << "Bool"; }

  void Printer::visit(const IntSort &) { _out << "Int"; }

  void Printer::visit(const RealSort &) { _out << "Real"; }

  void Printer::visit(const BitVecSort &sort) { _out << "(_ BitVec " << sort.width() << ")"; }

  void Printer::visit(const UninterpretedSort &sort) {
    if(!sort.arguments().empty()) { _out << '('; }
    _out << sort.name();
    for(const auto &argument: sort.arguments()) {
      _out << ' ';
      print(argument);
    }
    if(!sort.arguments().empty()) { _out << ')'; }
  }

  void Printer::visit(const EnumSort &sort) { _out << sort.name(); }

  void Printer::visit(const DatatypeSort &sort) { _out << sort.name(); }

  void Printer::visit(const UFSort &sort) {
    _out << "(->";
    for(const auto &domain_sort: sort.domain()) {
      _out << " ";
      print(domain_sort);
    }
    _out << " ";
    print(sort.range());
    _out << ")";
  }

  void Printer::visit(const ArraySort &sort) {
    _out << "(Array ";
    print(sort.index());
    _out << " ";
    print(sort.element());
    _out << ")";
  }

  void Printer::visit(const SizedArraySort &sort) {
    _out << "(SizedArray ";
    print(sort.element());
    _out << ")";
  }

  void Printer::visit(const SortR &) { throw std::logic_error("unsupported sort for printing"); }

  void Printer::_print_arguments(const std::vector<Expr> &arguments) {
    for(const auto &argument: arguments) {
      _out << " ";
      print(argument);
    }
    _out << ")";
  }

  void Printer::_print_variable_binding(const Expr &variable) {
    _out << "(";
    if(auto constant = std::dynamic_pointer_cast<Constant>(variable)) {
      _out << constant->name() << " ";
      print(constant->sort());
    } else {
      print(variable);
      _out << " ";
      print(variable->sort());
    }
    _out << ")";
  }

  std::string to_string(const Expr &expr) {
    std::ostringstream out;
    Printer(out).print(expr);
    return out.str();
  }

  std::string to_string(const Sort &sort) {
    std::ostringstream out;
    Printer(out).print(sort);
    return out.str();
  }

} // namespace termface::core
