# ctparsing as a C++ module: `import ctparsing;`
file(GLOB_RECURSE CTPARSING_HEADERS CONFIGURE_DEPENDS include/*.hpp)
add_library(ctparsing)
target_sources(
  ctparsing
  PUBLIC FILE_SET CXX_MODULES FILES ctparsing.cppm
  PUBLIC FILE_SET HEADERS BASE_DIRS include FILES ${CTPARSING_HEADERS})
target_compile_features(ctparsing PUBLIC cxx_std_23)
install(
  TARGETS ctparsing
  EXPORT ctparsing-targets
  FILE_SET CXX_MODULES DESTINATION ${CMAKE_INSTALL_LIBDIR}/cxx/ctparsing
  FILE_SET HEADERS DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
