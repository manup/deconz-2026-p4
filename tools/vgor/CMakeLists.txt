# vgor, the graphic tools: linked with p4's platform layer alone, and the base it brings.

add_library(vgor_grph STATIC src/grph/grph_spec.c src/grph/grph_read.c src/grph/grph_write.c src/grph/grph_check.c)
target_include_directories(vgor_grph PUBLIC src/grph)
target_link_libraries(vgor_grph PUBLIC deconz_base)
deconz_target_rules(vgor_grph)

add_library(vgor_program STATIC src/vgor/vgor_run.c src/vgor/vgor_check.c src/vgor/vgor_say.c)
target_include_directories(vgor_program PUBLIC src/vgor)
target_link_libraries(vgor_program PUBLIC vgor_grph deconz_platform)
deconz_target_rules(vgor_program)

add_executable(vgor src/vgor/vgor_main.c)
target_link_libraries(vgor PRIVATE vgor_program)
deconz_target_rules(vgor)

# ---- suites: each a program of its own, run by ctest under vgor.

add_library(vgor_harness STATIC test/harness/check.c)
target_include_directories(vgor_harness PUBLIC test/harness)
target_compile_definitions(vgor_harness PUBLIC VGOR_TREE_ROOT="${PROJECT_SOURCE_DIR}")
target_link_libraries(vgor_harness PUBLIC deconz_platform)
deconz_target_rules(vgor_harness)

function(vgor_suite name source)
    add_executable(vgor_${name} ${source})
    target_link_libraries(vgor_${name} PRIVATE vgor_harness ${ARGN})
    deconz_target_rules(vgor_${name})
    add_test(NAME vgor.${name} COMMAND vgor_${name} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(vgor.${name} PROPERTIES LABELS vgor TIMEOUT 60)
endfunction()

vgor_suite(grph_spec test/unit/grph_spec_test.c vgor_grph)
vgor_suite(grph_read test/unit/grph_read_test.c vgor_grph)
vgor_suite(grph_write test/unit/grph_write_test.c vgor_grph)
vgor_suite(grph_check test/unit/grph_check_test.c vgor_grph)
vgor_suite(grph_library test/integration/grph_library_test.c vgor_grph)
vgor_suite(check test/integration/vgor_check_test.c vgor_program)
vgor_suite(grph_fuzz test/fuzz/grph_fuzz.c vgor_grph)
