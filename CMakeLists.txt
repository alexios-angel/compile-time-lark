cmake_minimum_required(VERSION 3.14...4.3)
option(CTPARSING_MODULE "Build the module ctparsing, which needs C++23 and CMake 3.30" OFF)
if(CTPARSING_MODULE)
  include(cmake/import-std.cmake) # has to come before project()
endif()
project(
  ctparsing
  VERSION 0.1.0
  DESCRIPTION "Lark grammars that the compiler reads, checks and parses text with"
  HOMEPAGE_URL "https://github.com/alexios-angel/compile-time-parsing"
  LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  set(CTPARSING_IS_TOP ON)
else()
  set(CTPARSING_IS_TOP OFF)
endif()
set(CTPARSING_CXX_STANDARD 20 CACHE STRING "The oldest C++ that a user of ctparsing may choose: 17, 20 or 23")
option(CTPARSING_BUILD_TESTS "Build the tests, which ctest runs" ${CTPARSING_IS_TOP})
option(CTPARSING_CONSTEXPR_LIMITS "Let compilers work longer on a constant than they do by default" ON)
option(CTPARSING_STRICT "Treat warnings as errors, for work on ctparsing itself" OFF)

include(CMakePackageConfigHelpers)
include(GNUInstallDirs)

if(CTPARSING_MODULE)
  include(cmake/module.cmake)
  set(scope PUBLIC)
else()
  add_library(ctparsing INTERFACE)
  set(scope INTERFACE)
  target_compile_features(ctparsing INTERFACE cxx_std_${CTPARSING_CXX_STANDARD})
  target_include_directories(ctparsing INTERFACE $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
                                              $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
  install(TARGETS ctparsing EXPORT ctparsing-targets)
  install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} FILES_MATCHING PATTERN *.hpp)
endif()
add_library(ctparsing::ctparsing ALIAS ctparsing)

if(CTPARSING_CONSTEXPR_LIMITS)
  target_compile_options(
    ctparsing
    ${scope}
    $<$<CXX_COMPILER_ID:Clang,AppleClang>:-fconstexpr-steps=500000000;-fconstexpr-depth=1024>
    $<$<CXX_COMPILER_ID:GNU>:-fconstexpr-ops-limit=3000000000;-fconstexpr-loop-limit=10000000;-fconstexpr-depth=1024>
    $<$<CXX_COMPILER_ID:MSVC>:/constexpr:steps500000000;/constexpr:depth1024>)
endif()

if(CTPARSING_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# What find_package(ctparsing) and pkg-config read.
set(CTPARSING_CMAKE_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/ctparsing)
configure_package_config_file(cmake/ctparsing-config.cmake.in ctparsing-config.cmake
                              INSTALL_DESTINATION ${CTPARSING_CMAKE_DIR})
write_basic_package_version_file(ctparsing-config-version.cmake COMPATIBILITY SameMajorVersion ARCH_INDEPENDENT)
install(FILES ${PROJECT_BINARY_DIR}/ctparsing-config.cmake ${PROJECT_BINARY_DIR}/ctparsing-config-version.cmake
        DESTINATION ${CTPARSING_CMAKE_DIR})
install(EXPORT ctparsing-targets NAMESPACE ctparsing:: DESTINATION ${CTPARSING_CMAKE_DIR})
configure_file(cmake/ctparsing.pc.in ctparsing.pc @ONLY)
install(FILES ${PROJECT_BINARY_DIR}/ctparsing.pc DESTINATION ${CMAKE_INSTALL_DATADIR}/pkgconfig)
install(FILES LICENSE NOTICE DESTINATION ${CMAKE_INSTALL_DOCDIR})

# cpack -G DEB, RPM, TGZ or ZIP makes a package from a build folder. It has only
# text in it, which is the same for every system and processor.
if(CTPARSING_IS_TOP)
  set(CPACK_PACKAGE_FILE_NAME ${PROJECT_NAME}-${PROJECT_VERSION})
  set(CPACK_PACKAGE_CONTACT "${PROJECT_HOMEPAGE_URL}/issues")
  set(CPACK_DEBIAN_PACKAGE_NAME libctparsing-dev)
  set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE all)
  set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
  set(CPACK_RPM_PACKAGE_NAME libctparsing-devel)
  set(CPACK_RPM_PACKAGE_ARCHITECTURE noarch)
  include(CPack)
endif()
