file(GLOB example-sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

foreach(source ${example-sources})
  get_filename_component(example "${source}" NAME_WE)
  add_executable(ctlark-example-${example} "${source}")
  target_link_libraries(ctlark-example-${example} PRIVATE ctlark::ctlark)
  if(CTLARK_PCH AND CMAKE_VERSION VERSION_GREATER_EQUAL "3.16")
    target_precompile_headers(ctlark-example-${example} PRIVATE
      "${PROJECT_SOURCE_DIR}/include/ctlark.hpp")
  endif()
  add_test(NAME example-${example} COMMAND ctlark-example-${example})
endforeach()
