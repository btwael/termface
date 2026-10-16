// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include "termface/core/value.hh"

namespace termface::core {

  //*-- Universe
  class UniverseR {
  public:
    explicit UniverseR(Sort sort) : _sort(std::move(sort)) {}

    virtual ~UniverseR();

    //*- getters

    const Sort &sort() const { return _sort; };

    virtual bool is_finite() const = 0;

    virtual std::optional<std::size_t> size() const = 0;

    virtual std::optional<std::vector<Value>> values() const;

    virtual bool is_bool() const;

    virtual bool is_int() const;

    virtual bool is_real() const;

  private:
    Sort _sort;
  };

  using Universe = std::shared_ptr<UniverseR>;

  //*-- BoolUniverse
  class BoolUniverse: public UniverseR {
  public:
    explicit BoolUniverse(Sort sort) : UniverseR(std::move(sort)) {}

    ~BoolUniverse() override;

    //*- getters

    bool is_finite() const override;
    std::optional<std::size_t> size() const override;
    std::optional<std::vector<Value>> values() const override;
    bool is_bool() const override;
  };

  //*-- IntUniverse
  class IntUniverse: public UniverseR {
  public:
    explicit IntUniverse(Sort sort) : UniverseR(std::move(sort)) {}

    ~IntUniverse() override;

    //*- getters

    bool is_finite() const override;
    std::optional<std::size_t> size() const override;
    bool is_int() const override;
  };

  //*-- RealUniverse
  class RealUniverse: public UniverseR {
  public:
    explicit RealUniverse(Sort sort) : UniverseR(std::move(sort)) {}

    ~RealUniverse() override;

    bool is_finite() const override;
    std::optional<std::size_t> size() const override;
    bool is_real() const override;
  };

  //*-- BitVecUniverse
  class BitVecUniverse: public UniverseR {
  public:
    explicit BitVecUniverse(Sort sort) : UniverseR(std::move(sort)) {}

    ~BitVecUniverse() override;

    //*- getters

    bool is_finite() const override;
    std::optional<std::size_t> size() const override;
    std::optional<std::vector<Value>> values() const override;
  };

  //*-- UninterpretedUniverse
  class UninterpretedUniverse: public UniverseR {
  public:
    UninterpretedUniverse(Sort sort, std::size_t size /*, std::vector<std::string> elements = {}*/)
        : UniverseR(std::move(sort)), _size(size) /*, _elements(std::move(elements))*/ {}

    ~UninterpretedUniverse() override;

    bool is_finite() const override;

    std::optional<std::size_t> size() const override;

    /*const std::vector<std::string> &elements() const { return _elements; }*/

    /*std::string element(std::size_t index) const {
      if(index < _elements.size()) { return _elements.at(index); }
      auto sort = std::dynamic_pointer_cast<NamedSort>(this->sort());
      auto prefix = sort ? sort->name() : "u";
      return prefix + "!val!" + std::to_string(index);
    }*/

  private:
    std::size_t _size;
    //std::vector<std::string> _elements;
  };

  //*-- EnumUniverse
  class EnumUniverse: public UniverseR {
  public:
    EnumUniverse(Sort sort, std::vector<Value> values) : UniverseR(std::move(sort)), _values(std::move(values)) {}

    ~EnumUniverse() override;

    //*- getters

    bool is_finite() const override;
    std::optional<std::size_t> size() const override;
    std::optional<std::vector<Value>> values() const override;

  private:
    std::vector<Value> _values;
  };

  // TODO(btwael): other universes?

} // namespace termface::core
