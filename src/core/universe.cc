// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/universe.hh"

#include <limits>

#include "termface/core/context.hh"

namespace termface::core {

  //*-- Universe
  UniverseR::~UniverseR() = default;

  std::optional<std::vector<Value>> UniverseR::values() const { return std::nullopt; }

  bool UniverseR::is_bool() const { return false; }
  bool UniverseR::is_int() const { return false; }
  bool UniverseR::is_real() const { return false; }
  bool BoolUniverse::is_finite() const { return true; }

  //*-- BoolUniverse
  BoolUniverse::~BoolUniverse() = default;

  std::optional<std::size_t> BoolUniverse::size() const { return 2; }
  std::optional<std::vector<Value>> BoolUniverse::values() const {
    return std::vector<Value>{sort()->context().Bool.value(false), sort()->context().Bool.value(true)};
  }
  bool BoolUniverse::is_bool() const { return true; }
  bool IntUniverse::is_finite() const { return false; }

  //*-- IntUniverse
  IntUniverse::~IntUniverse() = default;

  std::optional<std::size_t> IntUniverse::size() const { return std::nullopt; }
  bool IntUniverse::is_int() const { return true; }

  //*-- RealUniverse
  RealUniverse::~RealUniverse() = default;

  bool RealUniverse::is_finite() const { return false; }
  std::optional<std::size_t> RealUniverse::size() const { return std::nullopt; }
  bool RealUniverse::is_real() const { return true; }

  //*-- BitVecUniverse
  BitVecUniverse::~BitVecUniverse() = default;

  bool BitVecUniverse::is_finite() const { return true; }

  std::optional<std::size_t> BitVecUniverse::size() const {
    auto bit_vector = std::dynamic_pointer_cast<BitVecSort>(sort());
    if(bit_vector->width() >= std::numeric_limits<std::size_t>::digits) { return std::nullopt; }
    return std::size_t{1} << bit_vector->width();
  }

  std::optional<std::vector<Value>> BitVecUniverse::values() const {
    auto bit_vector = std::dynamic_pointer_cast<BitVecSort>(sort());
    if(bit_vector->width() > 8) { return std::nullopt; }
    std::vector<Value> result;
    result.reserve(*size());
    for(std::size_t i = 0; i < *size(); ++i) {
      result.push_back(sort()->context().BitVec.value(std::to_string(i), bit_vector->width()));
    }
    return result;
  }

  //*-- UninterpretedUniverse
  UninterpretedUniverse::~UninterpretedUniverse() = default;

  bool UninterpretedUniverse::is_finite() const { return true; }
  std::optional<std::size_t> UninterpretedUniverse::size() const { return _size; }

  //*-- EnumUniverse
  EnumUniverse::~EnumUniverse() = default;

  bool EnumUniverse::is_finite() const { return true; }

  std::optional<std::size_t> EnumUniverse::size() const { return _values.size(); }

  std::optional<std::vector<Value>> EnumUniverse::values() const { return _values; }

} // namespace termface::core
