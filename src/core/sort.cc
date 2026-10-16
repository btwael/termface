// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/sort.hh"

#include "termface/core/context.hh"
#include "termface/core/visitor.hh"

namespace termface::core {

  //*-- Sort
  SortR::~SortR() = default;

  bool SortR::is_bool() const { return false; }
  bool SortR::has_name() const { return false; }
  bool SortR::is_int() const { return false; }
  bool SortR::is_real() const { return false; }
  bool SortR::is_bit_vector() const { return false; }
  bool SortR::is_enum() const { return false; }
  bool SortR::is_datatype() const { return false; }
  bool SortR::is_uf_sort() const { return false; }
  bool SortR::is_array() const { return false; }
  bool SortR::is_sized_array() const { return false; }

  //*-- NamedSort
  NamedSort::~NamedSort() = default;

  bool NamedSort::has_name() const { return true; }

  void NamedSort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

  //*-- BoolSort
  BoolSort::~BoolSort() = default;

  std::string BoolSort::name() const { return "Bool"; }
  bool BoolSort::is_bool() const { return true; }

  bool BoolSort::equals(const Sort &other) const {
    // `BoolSort`s of different `Context`s are also considered equals.
    // checking name is enough as we don't allow `Bool` as user-defined sort.
    if(this == other.get()) { return true; }
    if(!other) { return false; }
    return other->has_name() && std::dynamic_pointer_cast<NamedSort>(other)->name() == this->name();
  }

  void BoolSort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

  //*-- IntSort
  IntSort::~IntSort() = default;

  std::string IntSort::name() const { return "Int"; }
  bool IntSort::is_int() const { return true; }

  bool IntSort::equals(const Sort &other) const {
    // `IntSort`s of different `Context`s are also considered equals.
    // checking name is enough as we don't allow `Int` as user-defined sort.
    if(this == other.get()) { return true; }
    if(!other) { return false; }
    return other->has_name() && std::dynamic_pointer_cast<NamedSort>(other)->name() == this->name();
  }

  void IntSort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

  //*-- RealSort
  RealSort::~RealSort() = default;

  std::string RealSort::name() const { return "Real"; }
  bool RealSort::is_real() const { return true; }

  bool RealSort::equals(const Sort &other) const {
    return other && other->is_real();
  }

  void RealSort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

  //*-- BitVecSort
  BitVecSort::~BitVecSort() = default;

  bool BitVecSort::is_bit_vector() const { return true; }

  bool BitVecSort::equals(const Sort &other) const {
    auto bit_vector = std::dynamic_pointer_cast<BitVecSort>(other);
    return bit_vector && bit_vector->width() == _width;
  }

  void BitVecSort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

  //*-- UninterpretedSort
  UninterpretedSort::~UninterpretedSort() = default;

  bool UninterpretedSort::equals(const Sort &other) const {
    auto sort = std::dynamic_pointer_cast<UninterpretedSort>(other);
    if(!sort || &context() != &sort->context() || _name != sort->_name ||
       _arguments.size() != sort->_arguments.size()) {
      return false;
    }
    for(std::size_t i = 0; i < _arguments.size(); ++i) {
      if(!_arguments[i]->equals(sort->_arguments[i])) { return false; }
    }
    return true;
  }

  void UninterpretedSort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

  //*-- EnumSort
  EnumSort::~EnumSort() = default;

  bool EnumSort::is_enum() const { return true; }

  bool EnumSort::equals(const Sort &other) const { return this == other.get(); }

  void EnumSort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

  //*-- DatatypeSort
  DatatypeSort::~DatatypeSort() = default;

  bool DatatypeSort::is_datatype() const { return true; }

  bool DatatypeSort::equals(const Sort &other) const { return this == other.get(); }

  void DatatypeSort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

  //*-- UFSort
  UFSort::~UFSort() = default;

  bool UFSort::is_uf_sort() const { return true; }
  bool UFSort::is_relation() const { return this->range()->equals(this->context().Bool.sort()); }

  bool UFSort::equals(const Sort &other) const {
    if(this == other.get()) { return true; }
    // other must be a relation sort
    if(!other) { return false; }
    if(!other->is_uf_sort()) { return false; }
    auto as_rs = std::dynamic_pointer_cast<UFSort>(other);
    // must have the same domain
    if(this->domain().size() != as_rs->domain().size()) { return false; }
    for(std::size_t i = 0, lengthi = this->domain().size(); i < lengthi; i++) {
      if(!this->domain().at(i)->equals(as_rs->domain().at(i))) { return false; }
    }
    // must have the same range
    if(!this->range()->equals(as_rs->range())) { return false; }
    return true;
  }

  void UFSort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

  //*-- ArraySort
  ArraySort::~ArraySort() = default;

  bool ArraySort::is_array() const { return true; }

  bool ArraySort::equals(const Sort &other) const {
    if(this == other.get()) { return true; }
    if(!other || !other->is_array()) { return false; }
    auto as_array = std::dynamic_pointer_cast<ArraySort>(other);
    return _index->equals(as_array->index()) && _element->equals(as_array->element());
  }

  void ArraySort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

  //*-- SizedArraySort
  SizedArraySort::~SizedArraySort() = default;

  bool SizedArraySort::is_sized_array() const { return true; }

  bool SizedArraySort::equals(const Sort &other) const {
    if(this == other.get()) { return true; }
    auto sized_array = std::dynamic_pointer_cast<SizedArraySort>(other);
    return sized_array && _element->equals(sized_array->element());
  }

  void SizedArraySort::accept(SortVisitor &visitor) const { visitor.visit(*this); }

} // namespace termface::core
