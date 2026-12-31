# Every claim is a static_assert, so a test that compiles has passed most of
# what it tests. main() checks the rest, at run time.
file(GLOB sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

foreach(source ${sources})
  get_filename_component(test "${source}" NAME_WE)
  add_executable(ctlark-test-${test} "${source}")
  target_link_libraries(ctlark-test-${test} PRIVATE ctlark::ctlark)
  if(CTLARK_STRICT)
    target_compile_options(ctlark-test-${test} PRIVATE
      $<IF:$<CXX_COMPILER_ID:MSVC>,/W4;/WX;/wd4459,-Wall;-Wextra;-Wconversion;-pedantic;-Werror>)
  endif()
  if(CTLARK_PCH)
    target_precompile_headers(ctlark-test-${test} PRIVATE
      "${PROJECT_SOURCE_DIR}/include/ctlark.hpp")
  endif()
  add_test(NAME ${test} COMMAND ctlark-test-${test})
endforeach()
