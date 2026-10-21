# SPDX-License-Identifier: MIT
# Part of the termface project. See LICENSE for details.

add_library(termface.core STATIC
    bit_vector.cc
    context.cc
    datatype.cc
    evaluator.cc
    expr.cc
    free_variables.cc
    function.cc
    interpolator.cc
    model.cc
    printer.cc
    simplifier.cc
    simplifiers/absorbing.cc
    simplifiers/associative.cc
    simplifiers/idempotent.cc
    simplifiers/involutive.cc
    simplifiers/ite_elimination.cc
    simplifiers/literal_folding.cc
    simplifiers/neutral.cc
    simplifiers/quantifier_merge.cc
    simplifiers/quantifier_unused.cc
    solver.cc
    sort.cc
    substituter.cc
    universe.cc
    value.cc
    visitor.cc)

add_library(termface::core ALIAS termface.core)

target_compile_features(termface.core PUBLIC cxx_std_23)

target_include_directories(termface.core
    PUBLIC
    "${PROJECT_SOURCE_DIR}/include")
