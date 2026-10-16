// SPDX-License-Identifier: MIT
// Part of the termface project. See LICENSE for details.

#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <z3++.h>

namespace termface::solvers::z3 {

  inline std::optional<std::pair<std::string, std::vector<unsigned>>> bit_vector_operation(const ::z3::expr &expr) {
    if(!expr.is_app()) { return std::nullopt; }
    auto kind = expr.decl().decl_kind();
    const char *name = nullptr;
    switch(kind) {
      case Z3_OP_BNOT:
        name = "bvnot";
        break;
      case Z3_OP_BREDOR:
        name = "bvredor";
        break;
      case Z3_OP_BREDAND:
        name = "bvredand";
        break;
      case Z3_OP_BNEG:
        name = "bvneg";
        break;
      case Z3_OP_BAND:
        name = "bvand";
        break;
      case Z3_OP_BOR:
        name = "bvor";
        break;
      case Z3_OP_BXOR:
        name = "bvxor";
        break;
      case Z3_OP_BNAND:
        name = "bvnand";
        break;
      case Z3_OP_BNOR:
        name = "bvnor";
        break;
      case Z3_OP_BXNOR:
        name = "bvxnor";
        break;
      case Z3_OP_BCOMP:
        name = "bvcomp";
        break;
      case Z3_OP_BADD:
        name = "bvadd";
        break;
      case Z3_OP_BSUB:
        name = "bvsub";
        break;
      case Z3_OP_BMUL:
        name = "bvmul";
        break;
      case Z3_OP_BUDIV:
      case Z3_OP_BUDIV_I:
        name = "bvudiv";
        break;
      case Z3_OP_BUREM:
      case Z3_OP_BUREM_I:
        name = "bvurem";
        break;
      case Z3_OP_BSDIV:
      case Z3_OP_BSDIV_I:
        name = "bvsdiv";
        break;
      case Z3_OP_BSREM:
      case Z3_OP_BSREM_I:
        name = "bvsrem";
        break;
      case Z3_OP_BSMOD:
      case Z3_OP_BSMOD_I:
        name = "bvsmod";
        break;
      case Z3_OP_BSHL:
        name = "bvshl";
        break;
      case Z3_OP_BLSHR:
        name = "bvlshr";
        break;
      case Z3_OP_BASHR:
        name = "bvashr";
        break;
      case Z3_OP_ULT:
        name = "bvult";
        break;
      case Z3_OP_ULEQ:
        name = "bvule";
        break;
      case Z3_OP_UGT:
        name = "bvugt";
        break;
      case Z3_OP_UGEQ:
        name = "bvuge";
        break;
      case Z3_OP_SLT:
        name = "bvslt";
        break;
      case Z3_OP_SLEQ:
        name = "bvsle";
        break;
      case Z3_OP_SGT:
        name = "bvsgt";
        break;
      case Z3_OP_SGEQ:
        name = "bvsge";
        break;
      case Z3_OP_CONCAT:
        name = "concat";
        break;
      case Z3_OP_EXTRACT:
        name = "extract";
        break;
      case Z3_OP_REPEAT:
        name = "repeat";
        break;
      case Z3_OP_ZERO_EXT:
        name = "zero_extend";
        break;
      case Z3_OP_SIGN_EXT:
        name = "sign_extend";
        break;
      case Z3_OP_ROTATE_LEFT:
        name = "rotate_left";
        break;
      case Z3_OP_ROTATE_RIGHT:
        name = "rotate_right";
        break;
      case Z3_OP_INT2BV:
        name = "int_to_bv";
        break;
      case Z3_OP_BV2INT:
        name = "ubv_to_int";
        break;
      case Z3_OP_SBV2INT:
        name = "sbv_to_int";
        break;
      default:
        return std::nullopt;
    }
    std::vector<unsigned> indices;
    auto declaration = expr.decl();
    unsigned count = Z3_get_decl_num_parameters(expr.ctx(), declaration);
    if(kind == Z3_OP_EXTRACT || kind == Z3_OP_REPEAT || kind == Z3_OP_ZERO_EXT || kind == Z3_OP_SIGN_EXT ||
       kind == Z3_OP_ROTATE_LEFT || kind == Z3_OP_ROTATE_RIGHT || kind == Z3_OP_INT2BV) {
      for(unsigned i = 0; i < count; ++i) {
        indices.push_back(static_cast<unsigned>(Z3_get_decl_int_parameter(expr.ctx(), declaration, i)));
      }
      if(kind == Z3_OP_INT2BV && indices.empty()) { indices.push_back(expr.get_sort().bv_size()); }
    }
    return std::make_pair(std::string(name), std::move(indices));
  }

} // namespace termface::solvers::z3
