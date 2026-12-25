// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <cstddef>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <z3++.h>
#include "termface/core/expr.hh"
#include "termface/core/sort.hh"

namespace termface::core {
  class Context;
}

namespace termface::solvers::z3 {

  //*-- ExprEncoder
  class ExprEncoder {
  public:
    ExprEncoder(core::Context &context, ::z3::context &z3_context);

    //*- methods

    ::z3::sort encode(const core::Sort &sort);
    ::z3::expr encode(const core::Expr &expr);
    ::z3::expr encode_formula(const core::Expr &expr);
    ::z3::expr encode_symbol(const core::Constant &constant);

    ::z3::func_decl encode_function(const core::Constant &function, const core::UFSort &sort);

    std::shared_ptr<core::EnumSort> enum_sort(const ::z3::sort &sort) const;
    std::size_t enum_member_index(const ::z3::expr &value, const std::shared_ptr<core::EnumSort> &sort);

    struct DatatypeOperation {
      enum class Kind { constructor, tester, selector };
      Kind kind;
      std::shared_ptr<core::DatatypeSort> sort;
      std::size_t constructor;
      std::size_t field;
    };

    std::shared_ptr<core::DatatypeSort> datatype_sort(const ::z3::sort &sort) const;
    const DatatypeOperation *datatype_operation(const ::z3::func_decl &declaration) const;

    std::shared_ptr<core::SizedArraySort> sized_array_sort(const ::z3::sort &sort) const;
    ::z3::expr sized_array_data(const ::z3::expr &value, const std::shared_ptr<core::SizedArraySort> &sort);
    ::z3::expr sized_array_size(const ::z3::expr &value, const std::shared_ptr<core::SizedArraySort> &sort);

    core::Expr original_constant(const ::z3::expr &constant) const;
    core::Expr original_function(const ::z3::func_decl &function) const;

  private:
    struct EncodedEnum {
      std::shared_ptr<core::EnumSort> original;
      ::z3::sort sort;
      std::vector<::z3::func_decl> members;
    };

    struct EncodedDatatype {
      std::shared_ptr<core::DatatypeSort> original;
      ::z3::sort sort;
      std::vector<::z3::func_decl> constructors;
      std::vector<::z3::func_decl> testers;
      std::vector<std::vector<::z3::func_decl>> selectors;
    };

    struct EncodedSizedArray {
      std::shared_ptr<core::SizedArraySort> original;
      ::z3::sort sort;
      ::z3::func_decl constructor;
      ::z3::func_decl data;
      ::z3::func_decl size;
      ::z3::expr default_element;
    };

    struct ConstraintScope {
      std::vector<::z3::expr> constraints;
      std::unordered_set<unsigned> ids;
    };

    class BoundScopeGuard {
    public:
      explicit BoundScopeGuard(ExprEncoder &encoder);
      ~BoundScopeGuard();

      BoundScopeGuard(const BoundScopeGuard &) = delete;
      BoundScopeGuard &operator=(const BoundScopeGuard &) = delete;

    private:
      ExprEncoder &_encoder;
    };

    ::z3::expr _encode_raw(const core::Expr &expr);
    ::z3::expr _encode_constant(const core::Constant &constant);
    ::z3::expr _encode_literal(const core::Literal &literal);
    ::z3::expr _encode_operator_application(const core::OpAppExpr &application);
    ::z3::expr _encode_function_application(const core::UFAppExpr &application);
    ::z3::expr _encode_quantified(const core::QuantifiedExpr &quantified);

    const ::z3::func_decl &_prefix_function(bool count);
    ::z3::expr _encode_aggregate(const core::OpAppExpr &application, bool count);

    ::z3::expr _apply_operator(const core::Operator &op, const std::vector<::z3::expr> &arguments);

    ::z3::expr _equal(const ::z3::expr &left, const ::z3::expr &right, const core::Sort &sort);
    ::z3::expr _normalize(const ::z3::expr &value, const core::Sort &sort);
    ::z3::expr _well_formed(const ::z3::expr &value, const core::Sort &sort);
    bool _requires_custom_equality(const core::Sort &sort) const;
    bool _requires_well_formed(const core::Sort &sort) const;
    void _record_well_formed(const ::z3::expr &value, const core::Sort &sort, bool free_constant);
    ::z3::expr _with_constraints(const ::z3::expr &body, const std::vector<::z3::expr> &constraints);

    const EncodedEnum &_encode_enum(const std::shared_ptr<core::EnumSort> &sort);
    const EncodedDatatype &_encode_datatype(const std::shared_ptr<core::DatatypeSort> &sort);
    const EncodedSizedArray &_encode_sized_array(const std::shared_ptr<core::SizedArraySort> &sort);

    const ::z3::expr *_lookup_bound(const core::Constant &constant) const;

    core::Context &_context;
    ::z3::context &_z3_context;

    std::unordered_map<const core::Constant *, ::z3::expr> _constant_cache;
    std::unordered_map<const core::Constant *, ::z3::func_decl> _function_cache;
    std::unordered_map<unsigned, core::Expr> _original_constants;
    std::unordered_map<unsigned, core::Expr> _original_functions;
    std::unordered_map<const core::EnumSort *, EncodedEnum> _enum_cache;
    std::unordered_map<const core::DatatypeSort *, EncodedDatatype> _datatype_cache;
    std::unordered_map<unsigned, std::shared_ptr<core::DatatypeSort>> _datatype_sort_ids;
    std::unordered_map<unsigned, DatatypeOperation> _datatype_operations;
    std::size_t _datatype_counter = 0;
    std::unordered_map<const core::SizedArraySort *, EncodedSizedArray> _sized_array_cache;
    std::optional<::z3::func_decl> _sum_prefix;
    std::optional<::z3::func_decl> _count_prefix;
    std::vector<std::unordered_map<const core::ExprR *, ::z3::expr>> _bound_scopes;
    std::vector<ConstraintScope> _constraint_scopes;
    std::size_t _bound_counter = 0;
    std::size_t _sized_array_counter = 0;
  };

} // namespace termface::solvers::z3
