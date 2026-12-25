# SPDX-License-Identifier: MIT
# Part of the termface project. See LICENSE for details.

add_library(termface.solver.z3 STATIC
    expr_decoder.cc
    expr_encoder.cc
    interpolator.cc
    model.cc
    model_decoder.cc
    solver.cc)

add_library(termface::solver::z3 ALIAS termface.solver.z3)

target_compile_features(termface.solver.z3 PUBLIC cxx_std_23)

target_include_directories(termface.solver.z3
    PUBLIC
    "${PROJECT_SOURCE_DIR}/include")

set(TERMFACE_Z3_PROVIDER "system" CACHE STRING "Z3 provider: system or fetch")
set_property(CACHE TERMFACE_Z3_PROVIDER PROPERTY STRINGS system fetch)

if (TERMFACE_Z3_PROVIDER STREQUAL "system")
  find_package(Z3 CONFIG REQUIRED)
elseif (TERMFACE_Z3_PROVIDER STREQUAL "fetch")
  include(FetchContent)

  set(Z3_BUILD_LIBZ3_SHARED ON CACHE BOOL "" FORCE)
  set(Z3_BUILD_PYTHON_BINDINGS OFF CACHE BOOL "" FORCE)
  set(Z3_BUILD_DOTNET_BINDINGS OFF CACHE BOOL "" FORCE)
  set(Z3_BUILD_JAVA_BINDINGS OFF CACHE BOOL "" FORCE)
  set(Z3_ENABLE_EXAMPLE_TARGETS OFF CACHE BOOL "" FORCE)

  FetchContent_Declare(
      Z3
      GIT_REPOSITORY https://github.com/Z3Prover/z3.git
      GIT_TAG z3-4.16.0
      GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(Z3)

  target_include_directories(libz3 INTERFACE
      "$<BUILD_INTERFACE:${z3_SOURCE_DIR}/src/api/c++>")

  if (NOT TARGET z3::libz3)
    add_library(z3::libz3 ALIAS libz3)
  endif ()
else ()
  message(FATAL_ERROR "Unsupported TERMFACE_Z3_PROVIDER: ${TERMFACE_Z3_PROVIDER}")
endif ()

target_link_libraries(termface.solver.z3 PUBLIC termface.core z3::libz3)
