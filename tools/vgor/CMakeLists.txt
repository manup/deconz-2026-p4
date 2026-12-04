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

add_library(vgor_library STATIC src/library/library.c)
target_include_directories(vgor_library PUBLIC src/library)
target_link_libraries(vgor_library PUBLIC vgor_grph)
deconz_target_rules(vgor_library)

add_library(vgor_pose STATIC src/pose/pose_math.c src/pose/pose_index.c src/pose/pose_runner.c
    src/pose/pose_colour.c src/pose/pose_label.c src/pose/pose_given.c src/pose/pose_walk.c)
target_include_directories(vgor_pose PUBLIC src/pose)
target_link_libraries(vgor_pose PUBLIC vgor_library vgor_jsjson deconz_platform)
deconz_target_rules(vgor_pose)

# Inter, made from its files under the SIL OFL, kept beside its licence
add_library(vgor_font STATIC src/font/font.c font/inter.c)
target_include_directories(vgor_font PUBLIC src/font)
target_link_libraries(vgor_font PUBLIC deconz_base)
deconz_target_rules(vgor_font)

# the font's data made from Inter's files, by hand when the font changes: where HarfBuzz is
find_package(PkgConfig QUIET)

if(PKG_CONFIG_FOUND)
    pkg_check_modules(VGOR_HARFBUZZ QUIET IMPORTED_TARGET harfbuzz)
endif()

if(VGOR_HARFBUZZ_FOUND)
    add_executable(vgor_font_maker font/font_maker.c)
    target_link_libraries(vgor_font_maker PRIVATE deconz_platform PkgConfig::VGOR_HARFBUZZ)
    deconz_target_rules(vgor_font_maker)
endif()

add_library(vgor_raster STATIC src/raster/raster_line.c src/raster/raster_stroke.c src/raster/raster_fill.c)
target_include_directories(vgor_raster PUBLIC src/raster)
target_link_libraries(vgor_raster PUBLIC deconz_platform)
deconz_target_rules(vgor_raster)

add_library(vgor_png STATIC src/png/png.c src/png/png_chunk.c src/png/png_deflate.c)
target_include_directories(vgor_png PUBLIC src/png)
target_link_libraries(vgor_png PUBLIC deconz_base)
deconz_target_rules(vgor_png)

add_library(vgor_paint STATIC src/paint/paint_colour.c src/paint/paint_box.c src/paint/paint_ops.c)
target_include_directories(vgor_paint PUBLIC src/paint)
target_link_libraries(vgor_paint PUBLIC vgor_pose vgor_raster vgor_font)
deconz_target_rules(vgor_paint)

add_library(vgor_place STATIC src/place/place.c)
target_include_directories(vgor_place PUBLIC src/place)
target_link_libraries(vgor_place PUBLIC vgor_pose vgor_paint vgor_library)
deconz_target_rules(vgor_place)

add_library(vgor_program STATIC src/vgor/vgor_run.c src/vgor/vgor_check.c src/vgor/vgor_text.c src/vgor/vgor_say.c
    src/vgor/vgor_render.c src/vgor/vgor_library.c)
target_include_directories(vgor_program PUBLIC src/vgor)
target_link_libraries(vgor_program PUBLIC vgor_grph vgor_grph_text vgor_paint vgor_place vgor_png deconz_platform)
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

# the suites' own PNG reader, so that the writer is never read by itself
add_library(vgor_png_decode STATIC test/harness/png_decode.c)
target_include_directories(vgor_png_decode PUBLIC test/harness)
target_link_libraries(vgor_png_decode PUBLIC deconz_base)
deconz_target_rules(vgor_png_decode)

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
vgor_suite(library test/unit/library_test.c vgor_library)
vgor_suite(font test/unit/font_test.c vgor_font)
vgor_suite(raster test/unit/raster_test.c vgor_raster)
vgor_suite(paint test/unit/paint_test.c vgor_paint)
vgor_suite(pose test/unit/pose_test.c vgor_pose)
vgor_suite(pose_cases test/integration/pose_cases_test.c vgor_pose)
vgor_suite(place test/unit/place_test.c vgor_place vgor_grph_text)
vgor_suite(pictures test/integration/vgor_pictures_test.c vgor_program vgor_png_decode)
vgor_suite(render test/integration/vgor_render_test.c vgor_program vgor_png_decode)
vgor_suite(png test/unit/png_test.c vgor_png vgor_png_decode)
vgor_suite(png_fuzz test/fuzz/png_fuzz.c vgor_png vgor_png_decode)
