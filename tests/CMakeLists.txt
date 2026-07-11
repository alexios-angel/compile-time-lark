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
  else()
    add_library(ctlark-test-${test} OBJECT EXCLUDE_FROM_ALL "${source}")
  endif()
  target_link_libraries(ctlark-test-${test} PRIVATE ctlark::ctlark)
  if(CTLARK_PCH AND CMAKE_VERSION VERSION_GREATER_EQUAL "3.16")
    target_precompile_headers(ctlark-test-${test} PRIVATE
      "${PROJECT_SOURCE_DIR}/include/ctlark.hpp")
  endif()
  add_dependencies(ctlark-test ctlark-test-${test})
  if(test IN_LIST runtime-tests)
    add_test(NAME run-${test} COMMAND ctlark-test-${test})
  else()
    add_test(NAME compile-${test}
      COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --target ctlark-test-${test})
  endif()
endforeach()
