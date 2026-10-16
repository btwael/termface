// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/smtlib/source.hh"

namespace termface::smtlib {

  std::string_view SourceSpan::text() const {
    if(!source) { return {}; }
    return std::string_view(source->text).substr(begin.offset, end.offset - begin.offset);
  }

  SyntaxError::SyntaxError(std::string message, SourceSpan span)
      : std::runtime_error((span.source ? span.source->name : "<input>") + ":" + std::to_string(span.begin.line) + ":" +
                           std::to_string(span.begin.column) + ": " + message),
        _span(std::move(span)), _message(std::move(message)) {}

} // namespace termface::smtlib
