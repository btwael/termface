// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <string>
#include <memory>
#include <utility>
#include <vector>

namespace termface::core {

  class Context;
  class SortVisitor;

  //*-- Sort
  class SortR;

  using Sort = std::shared_ptr<SortR>;

  class SortR {
  public:
    explicit SortR(Context &context) : _context(context) {}

    virtual ~SortR();

    //*- getters

    Context &context() const { return _context; }

    virtual bool has_name() const;

    virtual bool is_bool() const;

    virtual bool is_int() const;

    virtual bool is_real() const;

    virtual bool is_bit_vector() const;

    virtual bool is_enum() const;

    virtual bool is_datatype() const;

    virtual bool is_uf_sort() const;

    virtual bool is_array() const;

    virtual bool is_sized_array() const;

    //*- methods

    /// Check if this sort is equal to `other` (this is structural equality w.r.t. `_context`).
    virtual bool equals(const Sort &other) const = 0;

    virtual void accept(SortVisitor &visitor) const = 0;

  private:
    Context &_context;
  };

  //*-- NamedSort
  /// A sort that has a name.
  class NamedSort: public SortR {
  public:
    explicit NamedSort(Context &context) : SortR(context) {}

    ~NamedSort() override;

    //*- getters

    virtual std::string name() const = 0;

    bool has_name() const override;

    //*- methods

    void accept(SortVisitor &visitor) const override;
  };

  //*-- BoolSort
  class BoolSort: public NamedSort {
  public:
    explicit BoolSort(Context &context) : NamedSort(context) {}

    ~BoolSort() override;

    //*- getters

    std::string name() const override;
    bool is_bool() const override;

    //*- methods

    bool equals(const Sort &other) const override;

    void accept(SortVisitor &visitor) const override;
  };

  //*-- IntSort
  class IntSort: public NamedSort {
  public:
    explicit IntSort(Context &context) : NamedSort(context) {}

    ~IntSort() override;

    //*- getters

    std::string name() const override;
    bool is_int() const override;

    //*- methods

    bool equals(const Sort &other) const override;

    void accept(SortVisitor &visitor) const override;
  };

  //*-- RealSort
  class RealSort: public NamedSort {
  public:
    explicit RealSort(Context &context) : NamedSort(context) {}

    ~RealSort() override;

    std::string name() const override;
    bool is_real() const override;
    bool equals(const Sort &other) const override;
    void accept(SortVisitor &visitor) const override;
  };

  //*-- BitVecSort
  class BitVecSort: public SortR {
  public:
    BitVecSort(unsigned width, Context &context) : SortR(context), _width(width) {}

    ~BitVecSort() override;

    //*- getters

    unsigned width() const { return _width; }

    bool is_bit_vector() const override;

    //*- methods

    bool equals(const Sort &other) const override;

    void accept(SortVisitor &visitor) const override;

  private:
    unsigned _width;
  };

  //*-- UninterpretedSort
  /// Applications of the same constructor name in one context have structural identity.
  class UninterpretedSort: public NamedSort {
  public:
    UninterpretedSort(std::string name, std::vector<Sort> arguments, Context &context)
        : NamedSort(context), _name(std::move(name)), _arguments(std::move(arguments)) {}

    ~UninterpretedSort() override;

    //*- getters

    std::string name() const override { return _name; }
    const std::vector<Sort> &arguments() const { return _arguments; }

    //*- methods

    bool equals(const Sort &other) const override;
    void accept(SortVisitor &visitor) const override;

  private:
    std::string _name;
    std::vector<Sort> _arguments;
  };

  //*-- EnumSort
  class EnumSort: public NamedSort {
  public:
    ~EnumSort() override;

    //*- getters

    std::string name() const override { return _name; }
    const std::vector<std::string> &members() const { return _members; }
    bool is_enum() const override;

    //*- methods

    bool equals(const Sort &other) const override;
    void accept(SortVisitor &visitor) const override;

  private:
    friend class Context;

    EnumSort(std::string name, std::vector<std::string> members, Context &context)
        : NamedSort(context), _name(std::move(name)), _members(std::move(members)) {}

    std::string _name;
    std::vector<std::string> _members;
  };

  //*-- DatatypeSort
  class DatatypeSort: public NamedSort {
  public:
    struct Field {
      std::string name;
      Sort sort;
    };

    struct Constructor {
      std::string name;
      std::vector<Field> fields;
    };

    DatatypeSort(std::string name, Context &context) : NamedSort(context), _name(std::move(name)) {}

    ~DatatypeSort() override;

    std::string name() const override { return _name; }
    const std::vector<Constructor> &constructors() const { return _constructors; }
    const std::vector<std::weak_ptr<DatatypeSort>> &group() const { return _group; }
    bool is_datatype() const override;
    bool is_complete() const { return _complete; }

    bool equals(const Sort &other) const override;
    void accept(SortVisitor &visitor) const override;

  private:
    friend class DatatypeGroup;

    std::string _name;
    std::vector<Constructor> _constructors;
    std::vector<std::weak_ptr<DatatypeSort>> _group;
    bool _complete = false;
  };

  //*-- UFSort
  class UFSort: public SortR {
  public:
    UFSort(std::vector<Sort> domain, Sort range, Context &context)
        : SortR(context), _domain(std::move(domain)), _range(std::move(range)) {}

    ~UFSort() override;

    //*- getters

    const std::vector<Sort> &domain() const { return _domain; }

    const Sort &range() const { return _range; }

    bool is_uf_sort() const override;

    bool is_relation() const;

    //*- methods

    bool equals(const Sort &other) const override;

    void accept(SortVisitor &visitor) const override;

  private:
    std::vector<Sort> _domain;
    Sort _range;
  };

  //*-- ArraySort
  class ArraySort: public SortR {
  public:
    ArraySort(Sort index, Sort element, Context &context)
        : SortR(context), _index(std::move(index)), _element(std::move(element)) {}

    ~ArraySort() override;

    //*- getters

    const Sort &index() const { return _index; }
    const Sort &element() const { return _element; }
    bool is_array() const override;

    //*- methods

    bool equals(const Sort &other) const override;

    void accept(SortVisitor &visitor) const override;

  private:
    Sort _index;
    Sort _element;
  };

  //*-- SizedArraySort
  /// A finite array indexed by Int.
  class SizedArraySort: public SortR {
  public:
    SizedArraySort(Sort element, Context &context) : SortR(context), _element(std::move(element)) {}

    ~SizedArraySort() override;

    //*- getters

    const Sort &element() const { return _element; }
    bool is_sized_array() const override;

    //*- methods

    bool equals(const Sort &other) const override;

    void accept(SortVisitor &visitor) const override;

  private:
    Sort _element;
  };

} // namespace termface::core
