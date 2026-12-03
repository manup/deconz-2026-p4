# vgor, the graphic tools: linked with p4's platform layer alone, and the base it brings.

add_library(vgor_grph STATIC src/grph/grph_spec.c src/grph/grph_read.c src/grph/grph_write.c src/grph/grph_check.c)
target_include_directories(vgor_grph PUBLIC src/grph)
target_link_libraries(vgor_grph PUBLIC deconz_base)
deconz_target_rules(vgor_grph)

# CJ from vendor/ alone: p4's cj target carries one of p4's own files with it
add_library(vgor_cj STATIC ${PROJECT_SOURCE_DIR}/vendor/cj/cj.c)
target_include_directories(vgor_cj PUBLIC ${PROJECT_SOURCE_DIR}/vendor/cj)

add_library(vgor_jsjson STATIC src/jsjson/jsjson_read.c src/jsjson/jsjson_write.c)
target_include_directories(vgor_jsjson PUBLIC src/jsjson)
target_link_libraries(vgor_jsjson PUBLIC vgor_cj deconz_platform)
deconz_target_rules(vgor_jsjson)

add_library(vgor_grph_text STATIC src/grph_text/grph_text_value.c src/grph_text/grph_text_names.c
    src/grph_text/grph_text_drawing.c src/grph_text/grph_text_behaviour.c src/grph_text/grph_text_compile.c
    src/grph_text/grph_text_decompile.c)
target_include_directories(vgor_grph_text PUBLIC src/grph_text)
target_link_libraries(vgor_grph_text PUBLIC vgor_grph vgor_jsjson)
deconz_target_rules(vgor_grph_text)

add_library(vgor_http_message STATIC src/http_message/http_message.c)
target_include_directories(vgor_http_message PUBLIC src/http_message)
target_link_libraries(vgor_http_message PUBLIC deconz_base)
deconz_target_rules(vgor_http_message)

add_library(vgor_program STATIC src/vgor/vgor_run.c src/vgor/vgor_args.c src/vgor/vgor_check.c src/vgor/vgor_text.c
    src/vgor/vgor_gateway.c src/vgor/vgor_transfer.c src/vgor/vgor_say.c)
target_include_directories(vgor_program PUBLIC src/vgor)
target_link_libraries(vgor_program PUBLIC vgor_grph vgor_grph_text vgor_http_message deconz_platform)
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
    add_executable(vgor_test_${name} ${source})
    target_link_libraries(vgor_test_${name} PRIVATE vgor_harness ${ARGN})
    deconz_target_rules(vgor_test_${name})
    add_test(NAME vgor.${name} COMMAND vgor_test_${name} WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(vgor.${name} PROPERTIES LABELS vgor TIMEOUT 60)
endfunction()

vgor_suite(grph_spec test/unit/grph_spec_test.c vgor_grph)
vgor_suite(grph_read test/unit/grph_read_test.c vgor_grph)
vgor_suite(grph_write test/unit/grph_write_test.c vgor_grph)
vgor_suite(grph_check test/unit/grph_check_test.c vgor_grph)
vgor_suite(grph_library test/integration/grph_library_test.c vgor_grph)
vgor_suite(check test/integration/vgor_check_test.c vgor_program)
vgor_suite(grph_fuzz test/fuzz/grph_fuzz.c vgor_grph)
vgor_suite(grph_text test/unit/grph_text_test.c vgor_grph_text)
vgor_suite(grph_text_cases test/unit/grph_text_cases_test.c vgor_grph_text)
vgor_suite(grph_text_library test/integration/grph_text_library_test.c vgor_grph_text)
vgor_suite(grph_text_large test/integration/grph_text_large_test.c vgor_grph_text)
vgor_suite(text test/integration/vgor_text_test.c vgor_program)
vgor_suite(grph_text_fuzz test/fuzz/grph_text_fuzz.c vgor_grph_text)
vgor_suite(http_message test/unit/http_message_test.c vgor_http_message)
vgor_suite(http_message_fuzz test/fuzz/http_message_fuzz.c vgor_http_message)
vgor_suite(transfer test/integration/vgor_transfer_test.c vgor_program)
