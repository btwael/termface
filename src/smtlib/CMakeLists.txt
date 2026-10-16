# SPDX-License-Identifier: MIT
# Part of the termface project. See LICENSE for details.

add_library(termface.smtlib STATIC
    environment.cc
    interpreter.cc
    lexer.cc
    parser.cc
    printer.cc
    source.cc
    token.cc)

add_library(termface::smtlib ALIAS termface.smtlib)

target_compile_features(termface.smtlib PUBLIC cxx_std_23)

target_include_directories(termface.smtlib
    PUBLIC
    "${PROJECT_SOURCE_DIR}/include")

target_link_libraries(termface.smtlib PUBLIC termface.core)
