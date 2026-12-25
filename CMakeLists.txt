# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Wael-Amine Boutglay

cmake_minimum_required(VERSION 3.31)

project(termface
    DESCRIPTION "Symbolic terms and SMT solver interfaces"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(src)

include(CTest)

if (BUILD_TESTING)
  include(FetchContent)

  FetchContent_Declare(
      googletest
      URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
  )
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)

  add_subdirectory(tests)
endif ()
