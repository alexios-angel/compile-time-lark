cmake_minimum_required(VERSION 3.25...4.3)
if(NOT CTPARSING_MODULE)
  set(CMAKE_CXX_SCAN_FOR_MODULES OFF) # for which clang needs a program that isn't always there
endif()

# GoogleTest and GoogleMock are built here and not taken from the system, so
# that they have the compiler, the flags and the C++ library of the tests.
include(FetchContent)
set(INSTALL_GTEST OFF)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
  URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
  SYSTEM)
FetchContent_MakeAvailable(googletest)
# As C++20, clang 14 can't read the <chrono> of a newer libstdc++.
set_target_properties(gtest gmock PROPERTIES CXX_STANDARD 17)

# Each .cpp file is a test. main.cpp makes a program of it.
add_library(ctparsing-test-main STATIC main.cpp)
target_link_libraries(ctparsing-test-main PUBLIC GTest::gmock)

# add_program(NAME SOURCE LIBRARIES...): a program that ctest runs.
function(add_program name source)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE ctparsing ${ARGN})
  if(MSVC)
    # C4459: a test has a global variable with the name of a local one in ctparsing.
    target_compile_options(${name} PRIVATE /utf-8 /W4 /wd4459 $<$<BOOL:${CTPARSING_STRICT}>:/WX>)
  else()
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wconversion -Wshadow -pedantic
                                           $<$<BOOL:${CTPARSING_STRICT}>:-Werror>)
  endif()
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77)
endfunction()

file(GLOB sources CONFIGURE_DEPENDS *.cpp)
list(REMOVE_ITEM sources ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp)
foreach(source IN LISTS sources)
  get_filename_component(name ${source} NAME_WE)
  add_program(test-${name} ${source} ctparsing-test-main)
endforeach()

# The examples write their grammars as template arguments, which needs C++20.
if(NOT CMAKE_CXX_STANDARD EQUAL 17)
  file(GLOB sources CONFIGURE_DEPENDS ../examples/*.cpp)
  foreach(source IN LISTS sources)
    get_filename_component(name ${source} NAME_WE)
    add_program(example-${name} ${source})
  endforeach()
endif()

if(CTPARSING_MODULE)
  add_program(module module/import.cpp)
endif()

# Programs that must not compile. The first line of each has what the compiler
# has to say.
file(GLOB sources CONFIGURE_DEPENDS refused/*.cpp)
foreach(source IN LISTS sources)
  get_filename_component(name ${source} NAME_WE)
  file(STRINGS ${source} says LIMIT_COUNT 1)
  string(REPLACE "// " "" says "${says}")
  add_library(refused-${name} OBJECT EXCLUDE_FROM_ALL ${source})
  target_link_libraries(refused-${name} PRIVATE ctparsing)
  add_test(NAME refused-${name}
           COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target refused-${name})
  set_tests_properties(refused-${name} PROPERTIES PASS_REGULAR_EXPRESSION "${says}"
                                                  RESOURCE_LOCK build)
endforeach()
