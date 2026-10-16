// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace termface::smtlib {

  //*-- Source
  struct Source {
    std::string text;
    std::string name = "<input>";
  };

  //*-- SourcePosition
  struct SourcePosition {
    std::size_t offset = 0;
    std::size_t line = 1;
    std::size_t column = 1;
  };

  //*-- SourceSpan
  /// Half-open byte range. The shared source keeps locations valid after parsing.
  struct SourceSpan {
    std::shared_ptr<const Source> source;
    SourcePosition begin;
    SourcePosition end;

    std::string_view text() const;
  };

  //*-- SyntaxError
  class SyntaxError: public std::runtime_error {
  public:
    SyntaxError(std::string message, SourceSpan span);

    const SourceSpan &span() const { return _span; }
    const std::string &message() const { return _message; }

  private:
    SourceSpan _span;
    std::string _message;
  };

} // namespace termface::smtlib
