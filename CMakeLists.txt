cmake_minimum_required(VERSION 3.20)

project(ZaraCompiler LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ZARA_BUILD_TESTS "Build GoogleTest-based tests" ON)

include(CheckCXXCompilerFlag)

set(ZARA_WARNING_FLAGS
    -Wall
    -Wextra
    -Werror
)

if(NOT MSVC)
  set(_saved_required_flags "${CMAKE_REQUIRED_FLAGS}")
  set(CMAKE_REQUIRED_FLAGS "-std=c++26")
  check_cxx_compiler_flag("-freflection" ZARA_HAS_REFLECTION)
  set(CMAKE_REQUIRED_FLAGS "${_saved_required_flags}")
  if(ZARA_HAS_REFLECTION)
    list(APPEND ZARA_WARNING_FLAGS -freflection)
  endif()
endif()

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

# Flex lexer generation
find_package(FLEX REQUIRED)
flex_target(ZaraLexer
  "${CMAKE_CURRENT_SOURCE_DIR}/src/lex.l"
  "${CMAKE_CURRENT_BINARY_DIR}/lex.yy.cc"
)

# Native x86-64 backend toolchain: GNU assembler (as) and linker (ld)
find_program(ZARA_AS_EXECUTABLE NAMES as)
if(NOT ZARA_AS_EXECUTABLE)
  message(FATAL_ERROR
    "GNU assembler ('as') is required for x86-64 native code generation. "
    "Install binutils or put 'as' on PATH."
  )
endif()

find_program(ZARA_LD_EXECUTABLE NAMES ld)
if(NOT ZARA_LD_EXECUTABLE)
  message(FATAL_ERROR
    "GNU linker ('ld') is required for x86-64 native code generation. "
    "Install binutils or put 'ld' on PATH."
  )
endif()

message(STATUS "Found assembler: ${ZARA_AS_EXECUTABLE}")
message(STATUS "Found linker: ${ZARA_LD_EXECUTABLE}")

# GNU Bison bottom-up parser generation
find_package(BISON REQUIRED)
bison_target(ZaraBison
  "${CMAKE_CURRENT_SOURCE_DIR}/src/BUParser.yy"
  "${CMAKE_CURRENT_BINARY_DIR}/BUParser.tab.cc"
)

if(NOT MSVC)
  set_source_files_properties("${FLEX_ZaraLexer_OUTPUTS}" PROPERTIES
    COMPILE_OPTIONS "-Wno-sign-compare;-Wno-unused-parameter;-Wno-unused-function"
  )
endif()

# Core compiler library (sources in src/, generated Flex scanner, headers in include/)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/BUParser.tab.cc"
    PROPERTIES COMPILE_OPTIONS
      "-Wno-sign-compare;-Wno-unused-parameter;-Wno-unused-function;-Wno-maybe-uninitialized;-Wno-unused-but-set-variable"
  )


# Core compiler library (sources in src/, generated Flex scanner and Bison
# parser, headers in include/)
file(GLOB ZARA_LIB_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")
list(FILTER ZARA_LIB_SOURCES EXCLUDE REGEX ".*/main\\.cpp$")

add_library(zara_compiler_lib
  ${ZARA_LIB_SOURCES}
  ${FLEX_ZaraLexer_OUTPUTS}
  ${BISON_ZaraBison_OUTPUTS}
)
target_include_directories(zara_compiler_lib PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
  "${CMAKE_CURRENT_BINARY_DIR}"
)
if(FLEX_INCLUDE_DIRS)
  target_include_directories(zara_compiler_lib PUBLIC ${FLEX_INCLUDE_DIRS})
endif()
target_compile_definitions(zara_compiler_lib PUBLIC
  ZARA_AS_EXECUTABLE="${ZARA_AS_EXECUTABLE}"
  ZARA_LD_EXECUTABLE="${ZARA_LD_EXECUTABLE}"
)
zara_set_warning_options(zara_compiler_lib PRIVATE)

# Main executable (if src/main.cpp is present)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
  add_executable(zara_compiler "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
  target_link_libraries(zara_compiler PRIVATE zara_compiler_lib)
  if(MINGW)
    target_link_libraries(zara_compiler PRIVATE stdc++exp)
  endif()
  zara_set_warning_options(zara_compiler PRIVATE)
endif()

# GoogleTest support (runs only when the test command such as `ctest` is executed)
if(ZARA_BUILD_TESTS)
  find_package(GTest QUIET)

  if(NOT GTest_FOUND)
    message(WARNING
      "GTest is not installed. Unit tests will not be built. "
      "Please install GoogleTest (e.g. gtest-devel or libgtest-dev) to run tests."
    )
  else()
    enable_testing()
    include(GoogleTest)

    file(GLOB ZARA_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
    if(ZARA_TEST_SOURCES)
      add_executable(zara_tests ${ZARA_TEST_SOURCES})
      target_include_directories(zara_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
      )
      target_link_libraries(zara_tests PRIVATE zara_compiler_lib GTest::gtest_main)
      if(TARGET zara_compiler)
        target_compile_definitions(zara_tests PRIVATE
          ZARA_COMPILER_EXECUTABLE="$<TARGET_FILE:zara_compiler>"
        )
        add_dependencies(zara_tests zara_compiler)
      endif()
      zara_set_warning_options(zara_tests PRIVATE)
      gtest_discover_tests(zara_tests DISCOVERY_MODE PRE_TEST)
    else()
      message(STATUS "No test sources found in ${CMAKE_CURRENT_SOURCE_DIR}/tests.")
    endif()
  endif()
endif()
