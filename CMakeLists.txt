cmake_minimum_required(VERSION 3.20)

project(ZaraCompiler LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ZARA_BUILD_TESTS "Build GoogleTest-based tests" ON)

set(ZARA_WARNING_FLAGS
    -Wall
    -Wextra
    -Werror
    -freflection
)

set(ZARA_MSVC_WARNING_FLAGS
    /W4
    /WX
)

function(zara_set_warning_options target scope)
  if(MSVC)
    target_compile_options(${target} ${scope} ${ZARA_MSVC_WARNING_FLAGS})
  else()
    target_compile_options(${target} ${scope} ${ZARA_WARNING_FLAGS})
  endif()
endfunction()

# Core compiler library (sources in src/, headers in include/)
file(GLOB ZARA_LIB_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
# Exclude main.cpp from library; it is the app entry point.
list(FILTER ZARA_LIB_SOURCES EXCLUDE REGEX ".*/main\\.cpp$")

add_library(zara_compiler_lib ${ZARA_LIB_SOURCES})
target_include_directories(zara_compiler_lib PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
zara_set_warning_options(zara_compiler_lib PRIVATE)

# Main executable
add_executable(zara_compiler "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
target_link_libraries(zara_compiler PRIVATE zara_compiler_lib)
target_include_directories(zara_compiler PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
zara_set_warning_options(zara_compiler PRIVATE)

if(ZARA_BUILD_TESTS)
  find_package(GTest QUIET)

  if(NOT GTest_FOUND)
    include(FetchContent)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
      googletest
      GIT_REPOSITORY https://github.com/google/googletest.git
      GIT_TAG v1.15.2
    )
    FetchContent_MakeAvailable(googletest)
  endif()

  enable_testing()
  include(GoogleTest)

  file(GLOB ZARA_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
  if(ZARA_TEST_SOURCES)
    add_executable(zara_tests ${ZARA_TEST_SOURCES})
    target_include_directories(zara_tests PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}/include"
    )
    target_link_libraries(zara_tests PRIVATE zara_compiler_lib GTest::gtest_main)
    zara_set_warning_options(zara_tests PRIVATE)
    gtest_discover_tests(zara_tests DISCOVERY_MODE PRE_TEST)
  endif()
endif()
