# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Wael-Amine Boutglay

add_executable(termface.core.tests
    core/bit_vector_tests.cc
    core/application_tests.cc
    core/array_value_tests.cc
    core/constant_tests.cc
    core/context_validation_tests.cc
    core/datatype_tests.cc
    core/evaluator_tests.cc
    core/free_variable_tests.cc
    core/function_value_tests.cc
    core/literal_tests.cc
    core/operator_tests.cc
    core/printer_tests.cc
    core/quantifier_tests.cc
    core/simplifier_tests.cc
    core/sized_array_tests.cc
    core/sort_tests.cc
    core/substituter_tests.cc
    core/value_tests.cc
    core/visitor_tests.cc)

target_link_libraries(termface.core.tests
    PRIVATE
    termface::core
    GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(termface.core.tests)

add_executable(termface.z3.tests
    solvers/z3_interpolator_tests.cc
    solvers/z3_tests.cc)

target_link_libraries(termface.z3.tests
    PRIVATE
    termface::solver::z3
    GTest::gtest_main)

gtest_discover_tests(termface.z3.tests)

add_executable(termface.smtlib.tests
    smtlib/interpreter_tests.cc
    smtlib/lexer_tests.cc
    smtlib/parser_tests.cc
    smtlib/printer_tests.cc)

target_link_libraries(termface.smtlib.tests
    PRIVATE
    termface::smtlib
    GTest::gtest_main)

gtest_discover_tests(termface.smtlib.tests)
