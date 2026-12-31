# ctlark as a C++ module: `import ctlark;`
file(GLOB_RECURSE CTLARK_HEADERS CONFIGURE_DEPENDS include/*.hpp)
add_library(ctlark)
target_sources(
  ctlark
  PUBLIC FILE_SET CXX_MODULES FILES ctlark.cppm
  PUBLIC FILE_SET HEADERS BASE_DIRS include FILES ${CTLARK_HEADERS})
target_compile_features(ctlark PUBLIC cxx_std_23)
install(
  TARGETS ctlark
  EXPORT ctlark-targets
  FILE_SET CXX_MODULES DESTINATION ${CMAKE_INSTALL_LIBDIR}/cxx/ctlark
  FILE_SET HEADERS DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
