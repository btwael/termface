// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#include "termface/core/context.hh"

#include <algorithm>
#include <stdexcept>
#include <unordered_set>

namespace termface::core {

  namespace {

    std::size_t constructor_index(const DatatypeSort &sort, std::string_view name) {
      const auto &constructors = sort.constructors();
      for(std::size_t i = 0; i < constructors.size(); ++i) {
        if(constructors[i].name == name) { return i; }
      }
      throw std::invalid_argument("unknown datatype constructor: " + std::string(name));
    }

    std::pair<std::size_t, std::size_t> field_index(const DatatypeSort &sort, std::string_view name) {
      const auto &constructors = sort.constructors();
      for(std::size_t i = 0; i < constructors.size(); ++i) {
        for(std::size_t j = 0; j < constructors[i].fields.size(); ++j) {
          if(constructors[i].fields[j].name == name) { return {i, j}; }
        }
      }
      throw std::invalid_argument("unknown datatype selector: " + std::string(name));
    }

    bool contains_group_sort(const Sort &sort, const std::vector<std::shared_ptr<DatatypeSort>> &group) {
      if(auto datatype = std::dynamic_pointer_cast<DatatypeSort>(sort)) {
        return std::ranges::find(group, datatype) != group.end();
      }
      if(auto array = std::dynamic_pointer_cast<ArraySort>(sort)) {
        return contains_group_sort(array->index(), group) || contains_group_sort(array->element(), group);
      }
      if(auto array = std::dynamic_pointer_cast<SizedArraySort>(sort)) {
        return contains_group_sort(array->element(), group);
      }
      if(auto uninterpreted = std::dynamic_pointer_cast<UninterpretedSort>(sort)) {
        return std::ranges::any_of(uninterpreted->arguments(),
                                   [&](const Sort &argument) { return contains_group_sort(argument, group); });
      }
      return false;
    }

  } // namespace

  //*-- DatatypeType
  void DatatypeType::_validate() const {
    if(!_sort || !_sort->is_complete() || &_sort->context() != _context) {
      throw std::invalid_argument("datatype type is not built in this context");
    }
  }

  Expr DatatypeType::constant(std::string name) const {
    _validate();
    return _context->constant(std::move(name), _sort);
  }

  Expr DatatypeType::make(std::string_view constructor, std::vector<Expr> fields) const {
    _validate();
    auto index = constructor_index(*_sort, constructor);
    const auto &signature = _sort->constructors()[index].fields;
    if(fields.size() != signature.size()) { throw std::invalid_argument("datatype constructor arity does not match"); }
    bool ground = true;
    std::vector<Value> values;
    values.reserve(fields.size());
    for(std::size_t i = 0; i < fields.size(); ++i) {
      if(!fields[i] || !signature[i].sort->equals(fields[i]->sort())) {
        throw std::invalid_argument("datatype constructor field sort does not match");
      }
      auto literal = std::dynamic_pointer_cast<Literal>(fields[i]);
      if(literal) {
        values.push_back(literal->value());
      } else {
        ground = false;
      }
    }
    if(ground) { return std::make_shared<DatatypeValue>(_sort, index, std::move(values), *_context)->expr(); }
    return _context->apply(_context->_datatype_operator(_sort, Context::DatatypeOperation::Kind::constructor, index),
                           std::move(fields));
  }

  Expr DatatypeType::is(std::string_view constructor, Expr value) const {
    _validate();
    auto index = constructor_index(*_sort, constructor);
    return _context->apply(_context->_datatype_operator(_sort, Context::DatatypeOperation::Kind::tester, index),
                           {std::move(value)});
  }

  Expr DatatypeType::select(std::string_view field, Expr value) const {
    _validate();
    auto [constructor, index] = field_index(*_sort, field);
    return _context->apply(
            _context->_datatype_operator(_sort, Context::DatatypeOperation::Kind::selector, constructor, index),
            {std::move(value)});
  }

  //*-- DatatypeGroup
  DatatypeGroup::Declaration DatatypeGroup::declare(std::string name) {
    auto &_built = _state->built;
    auto &_sorts = _state->sorts;
    auto *_context = _state->context;
    if(_built) { throw std::logic_error("datatype group is already built"); }
    if(name.empty()) { throw std::invalid_argument("datatype name is empty"); }
    for(const auto &sort: _sorts) {
      if(sort->name() == name) { throw std::invalid_argument("duplicate datatype name: " + name); }
    }
    auto sort = std::make_shared<DatatypeSort>(std::move(name), *_context);
    _sorts.push_back(sort);
    return Declaration(_state, std::move(sort));
  }

  void DatatypeGroup::Declaration::add_constructor(std::string name, std::vector<DatatypeSort::Field> fields) {
    if(_state->built) { throw std::logic_error("datatype group is already built"); }
    if(name.empty()) { throw std::invalid_argument("datatype constructor name is empty"); }
    for(const auto &constructor: _sort->constructors()) {
      if(constructor.name == name) { throw std::invalid_argument("duplicate datatype constructor: " + name); }
    }
    std::unordered_set<std::string> names;
    for(const auto &field: fields) {
      if(field.name.empty() || !field.sort || &field.sort->context() != _state->context || field.sort->is_uf_sort() ||
         !names.insert(field.name).second) {
        throw std::invalid_argument("invalid datatype selector");
      }
      for(const auto &constructor: _sort->constructors()) {
        for(const auto &existing: constructor.fields) {
          if(existing.name == field.name) { throw std::invalid_argument("duplicate datatype selector: " + field.name); }
        }
      }
    }
    _sort->_constructors.push_back({std::move(name), std::move(fields)});
  }

  std::unordered_map<std::string, DatatypeType> DatatypeGroup::build() {
    auto &_built = _state->built;
    auto &_sorts = _state->sorts;
    auto *_context = _state->context;
    if(_built) { throw std::logic_error("datatype group is already built"); }
    if(_sorts.empty()) { throw std::invalid_argument("datatype group is empty"); }

    std::unordered_set<std::string> constructor_names;
    for(const auto &sort: _sorts) {
      if(sort->constructors().empty()) { throw std::invalid_argument("datatype has no constructors: " + sort->name()); }
      for(const auto &constructor: sort->constructors()) {
        if(!constructor_names.insert(constructor.name).second) {
          throw std::invalid_argument("duplicate datatype constructor: " + constructor.name);
        }
        for(const auto &field: constructor.fields) {
          if(auto referenced = std::dynamic_pointer_cast<DatatypeSort>(field.sort);
             referenced && !referenced->is_complete() && std::ranges::find(_sorts, referenced) == _sorts.end()) {
            throw std::invalid_argument("datatype field refers to an unbuilt group");
          }
          if(!std::dynamic_pointer_cast<DatatypeSort>(field.sort) && contains_group_sort(field.sort, _sorts)) {
            throw std::invalid_argument("recursive datatype sort must occur directly as a field sort");
          }
        }
      }
    }

    std::unordered_set<const DatatypeSort *> inhabited;
    bool changed;
    do {
      changed = false;
      for(const auto &sort: _sorts) {
        if(inhabited.contains(sort.get())) { continue; }
        for(const auto &constructor: sort->constructors()) {
          bool available = std::ranges::all_of(constructor.fields, [&](const DatatypeSort::Field &field) {
            auto referenced = std::dynamic_pointer_cast<DatatypeSort>(field.sort);
            return !referenced || referenced->is_complete() || inhabited.contains(referenced.get());
          });
          if(available) {
            changed = inhabited.insert(sort.get()).second;
            break;
          }
        }
      }
    } while(changed);
    if(inhabited.size() != _sorts.size()) { throw std::invalid_argument("datatype group is not well founded"); }

    std::unordered_map<std::string, DatatypeType> result;
    for(const auto &sort: _sorts) {
      for(const auto &member: _sorts) { sort->_group.push_back(member); }
      sort->_complete = true;
      result.emplace(sort->name(), DatatypeType(sort, *_context));
    }
    _context->_datatype_groups.push_back(_sorts);
    _built = true;
    return result;
  }

  //*-- Context
  const Operator &Context::_datatype_operator(std::shared_ptr<DatatypeSort> sort, DatatypeOperation::Kind kind,
                                              std::size_t constructor, std::size_t field) const {
    auto key = std::make_tuple(sort.get(), kind, constructor, field);
    if(auto found = _datatype_operators.find(key); found != _datatype_operators.end()) { return *found->second; }
    const auto &definition = sort->constructors().at(constructor);
    std::vector<Sort> domain;
    Sort range;
    std::string name;
    if(kind == DatatypeOperation::Kind::constructor) {
      name = definition.name;
      for(const auto &selector: definition.fields) { domain.push_back(selector.sort); }
      range = sort;
    } else {
      domain.push_back(sort);
      name = kind == DatatypeOperation::Kind::tester ? "(_ is " + definition.name + ")"
                                                     : definition.fields.at(field).name;
      range = kind == DatatypeOperation::Kind::tester ? Bool.sort() : definition.fields.at(field).sort;
    }
    auto op =
            OperatorBuilder(const_cast<Context &>(*this))
                    .domain(std::move(domain))
                    .range(std::move(range))
                    .evaluate([this, sort, kind, constructor,
                               field](const std::vector<Value> &values) -> std::optional<Value> {
                      if(kind == DatatypeOperation::Kind::constructor) {
                        return std::make_shared<DatatypeValue>(sort, constructor, values, const_cast<Context &>(*this));
                      }
                      auto value = std::dynamic_pointer_cast<DatatypeValue>(values.at(0));
                      if(!value) { return std::nullopt; }
                      if(kind == DatatypeOperation::Kind::tester) {
                        return Bool.value(value->constructor() == constructor);
                      }
                      if(value->constructor() == constructor) { return value->fields().at(field); }
                      return std::nullopt;
                    })
                    .build(std::move(name));
    _datatype_operations.emplace(op.get(), DatatypeOperation{kind, sort, constructor, field});
    return *_datatype_operators.emplace(std::move(key), std::move(op)).first->second;
  }

  const Context::DatatypeOperation *Context::datatype_operation(const Operator *op) const {
    auto found = _datatype_operations.find(op);
    return found == _datatype_operations.end() ? nullptr : &found->second;
  }

} // namespace termface::core
