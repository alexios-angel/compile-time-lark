file(GLOB example-sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

foreach(source ${example-sources})
  get_filename_component(example "${source}" NAME_WE)
  add_executable(ctlark-example-${example} "${source}")
  target_link_libraries(ctlark-example-${example} PRIVATE ctlark::ctlark)
  add_test(NAME example-${example} COMMAND ctlark-example-${example})
endforeach()
