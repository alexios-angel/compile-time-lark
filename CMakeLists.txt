cmake_minimum_required(VERSION 3.14...4.3)
option(CTLARK_MODULE "Build the module ctlark, which needs C++23 and CMake 3.30" OFF)
if(CTLARK_MODULE)
  include(cmake/import-std.cmake) # has to come before project()
endif()
project(
  ctlark
  VERSION 0.1.0
  DESCRIPTION "Lark grammars that the compiler reads, checks and parses text with"
  HOMEPAGE_URL "https://github.com/alexios-angel/compile-time-lark"
  LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  set(CTLARK_IS_TOP ON)
else()
  set(CTLARK_IS_TOP OFF)
endif()
set(CTLARK_CXX_STANDARD 20 CACHE STRING "The oldest C++ that a user of ctlark may choose: 17, 20 or 23")
option(CTLARK_BUILD_TESTS "Build the tests, which ctest runs" ${CTLARK_IS_TOP})
option(CTLARK_CONSTEXPR_LIMITS "Let compilers work longer on a constant than they do by default" ON)
option(CTLARK_STRICT "Treat warnings as errors, for work on ctlark itself" OFF)

include(CMakePackageConfigHelpers)
include(GNUInstallDirs)

if(CTLARK_MODULE)
  include(cmake/module.cmake)
  set(scope PUBLIC)
else()
  add_library(ctlark INTERFACE)
  set(scope INTERFACE)
  target_compile_features(ctlark INTERFACE cxx_std_${CTLARK_CXX_STANDARD})
  target_include_directories(ctlark INTERFACE $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
                                              $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
  install(TARGETS ctlark EXPORT ctlark-targets)
  install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} FILES_MATCHING PATTERN *.hpp)
endif()
add_library(ctlark::ctlark ALIAS ctlark)

if(CTLARK_CONSTEXPR_LIMITS)
  target_compile_options(
    ctlark
    ${scope}
    $<$<CXX_COMPILER_ID:Clang,AppleClang>:-fconstexpr-steps=500000000;-fconstexpr-depth=1024>
    $<$<CXX_COMPILER_ID:GNU>:-fconstexpr-ops-limit=3000000000;-fconstexpr-loop-limit=10000000;-fconstexpr-depth=1024>
    $<$<CXX_COMPILER_ID:MSVC>:/constexpr:steps500000000;/constexpr:depth1024>)
endif()

if(CTLARK_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# What find_package(ctlark) and pkg-config read.
set(CTLARK_CMAKE_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/ctlark)
configure_package_config_file(cmake/ctlark-config.cmake.in ctlark-config.cmake
                              INSTALL_DESTINATION ${CTLARK_CMAKE_DIR})
write_basic_package_version_file(ctlark-config-version.cmake COMPATIBILITY SameMajorVersion ARCH_INDEPENDENT)
install(FILES ${PROJECT_BINARY_DIR}/ctlark-config.cmake ${PROJECT_BINARY_DIR}/ctlark-config-version.cmake
        DESTINATION ${CTLARK_CMAKE_DIR})
install(EXPORT ctlark-targets NAMESPACE ctlark:: DESTINATION ${CTLARK_CMAKE_DIR})
configure_file(cmake/ctlark.pc.in ctlark.pc @ONLY)
install(FILES ${PROJECT_BINARY_DIR}/ctlark.pc DESTINATION ${CMAKE_INSTALL_DATADIR}/pkgconfig)
install(FILES LICENSE NOTICE DESTINATION ${CMAKE_INSTALL_DOCDIR})

# cpack -G DEB, RPM, TGZ or ZIP makes a package from a build folder. It has only
# text in it, which is the same for every system and processor.
if(CTLARK_IS_TOP)
  set(CPACK_PACKAGE_FILE_NAME ${PROJECT_NAME}-${PROJECT_VERSION})
  set(CPACK_PACKAGE_CONTACT "${PROJECT_HOMEPAGE_URL}/issues")
  set(CPACK_DEBIAN_PACKAGE_NAME libctlark-dev)
  set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE all)
  set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
  set(CPACK_RPM_PACKAGE_NAME libctlark-devel)
  set(CPACK_RPM_PACKAGE_ARCHITECTURE noarch)
  include(CPack)
endif()
