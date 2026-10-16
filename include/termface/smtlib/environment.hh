// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "termface/core/expr.hh"
#include "termface/smtlib/ast.hh"

namespace termface::smtlib {

  //*-- FunctionBinding
  struct DatatypeFunctionBinding {
    enum class Kind { constructor, selector };
    Kind kind;
    std::shared_ptr<core::DatatypeSort> sort;
    std::size_t constructor;
    std::size_t field = 0;
  };

  struct FunctionBinding {
    Symbol name;
    core::Expr symbol;
    std::vector<core::Sort> domain;
    core::Sort range;
    std::vector<core::Expr> parameters;
    core::Expr body; // Null for declarations; definitions retain their elaborated body.
    std::optional<DatatypeFunctionBinding> datatype;
  };

  //*-- SortBinding
  struct SortBinding {
    Symbol name;
    std::size_t arity = 0;
    std::string constructor;
    std::vector<core::Sort> parameters;
    core::Sort body; // Null for declarations; aliases retain their elaborated body.
    std::shared_ptr<core::DatatypeSort> datatype;
  };

  //*-- Environment
  /// Read-only view for extensions. Names are decoded, without SMT-LIB quoting.
  class Environment {
  public:
    const FunctionBinding *find_function(const std::string &name) const;
    const SortBinding *find_sort(const std::string &name) const;
    core::Expr find_local(const std::string &name) const;
    core::Sort find_sort_parameter(const std::string &name) const;
    const Symbol *original_name(const core::Expr &symbol) const;
    std::size_t level() const { return _frames.size() - 1; }

  private:
    friend class Interpreter;

    struct Frame {
      std::unordered_map<std::string, FunctionBinding> functions;
      std::unordered_map<std::string, SortBinding> sorts;
    };

    std::vector<Frame> _frames{1};
    std::vector<std::unordered_map<std::string, core::Expr>> _locals;
    std::vector<std::unordered_map<std::string, core::Sort>> _sort_parameters;
    // Keep spelling for identities already handed to clients, including popped declarations until reset.
    std::unordered_map<core::Expr, Symbol> _names;
  };

} // namespace termface::smtlib
