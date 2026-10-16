// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/smtlib/environment.hh"

namespace termface::smtlib {

  const FunctionBinding *Environment::find_function(const std::string &name) const {
    for(auto frame = _frames.rbegin(); frame != _frames.rend(); ++frame) {
      auto found = frame->functions.find(name);
      if(found != frame->functions.end()) { return &found->second; }
    }
    return nullptr;
  }

  const SortBinding *Environment::find_sort(const std::string &name) const {
    for(auto frame = _frames.rbegin(); frame != _frames.rend(); ++frame) {
      auto found = frame->sorts.find(name);
      if(found != frame->sorts.end()) { return &found->second; }
    }
    return nullptr;
  }

  core::Expr Environment::find_local(const std::string &name) const {
    for(auto scope = _locals.rbegin(); scope != _locals.rend(); ++scope) {
      auto found = scope->find(name);
      if(found != scope->end()) { return found->second; }
    }
    return {};
  }

  core::Sort Environment::find_sort_parameter(const std::string &name) const {
    for(auto scope = _sort_parameters.rbegin(); scope != _sort_parameters.rend(); ++scope) {
      auto found = scope->find(name);
      if(found != scope->end()) { return found->second; }
    }
    return {};
  }

  const Symbol *Environment::original_name(const core::Expr &symbol) const {
    auto found = _names.find(symbol);
    return found == _names.end() ? nullptr : &found->second;
  }

} // namespace termface::smtlib
