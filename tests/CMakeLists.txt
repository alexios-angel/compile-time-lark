# the suite is static_asserts: compiling a test IS running it
add_custom_target(ctlark-test ALL)

file(GLOB test-sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

# tests with a main() run; the rest are static_assert suites where
# compiling is the test
set(runtime-tests "")

foreach(source ${test-sources})
  get_filename_component(test "${source}" NAME_WE)
  if(test IN_LIST runtime-tests)
    add_executable(ctlark-test-${test} "${source}")
    target_link_libraries(ctlark-test-${test} PRIVATE ctlark::ctlark)
    add_dependencies(ctlark-test ctlark-test-${test})
    add_test(NAME run-${test} COMMAND ctlark-test-${test})
  else()
    add_library(ctlark-test-${test} OBJECT EXCLUDE_FROM_ALL "${source}")
    target_link_libraries(ctlark-test-${test} PRIVATE ctlark::ctlark)
    add_dependencies(ctlark-test ctlark-test-${test})
    add_test(NAME compile-${test}
      COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target ctlark-test-${test})
  endif()
endforeach()
