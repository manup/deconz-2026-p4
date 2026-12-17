cmake_minimum_required(VERSION 3.16)

project(deconz_p4 VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(DECONZ_WERROR "Warnings are errors in src/ and test/" ON)
set(DECONZ_SANITIZE "" CACHE STRING "Build everything with sanitizers: address (ASan and UBSan) or thread (TSan)")
option(DECONZ_FUZZ "Link the fuzz targets with libFuzzer (needs LLVM clang) instead of the replay driver" OFF)
set(DECONZ_SYSTEM_RAM_MB 64 CACHE STRING "The system's RAM in MB the sizes are built for: src/base/dc_sizes_<n>mb.h")

if (NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/base/dc_sizes_${DECONZ_SYSTEM_RAM_MB}mb.h)
    message(FATAL_ERROR "DECONZ_SYSTEM_RAM_MB=${DECONZ_SYSTEM_RAM_MB} names no src/base/dc_sizes_<n>mb.h")
endif ()

if (DECONZ_FUZZ AND NOT DECONZ_SANITIZE)
    set(DECONZ_SANITIZE address)
endif ()

if (DECONZ_SANITIZE STREQUAL "address")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
elseif (DECONZ_SANITIZE STREQUAL "thread")
    add_compile_options(-fsanitize=thread)
    add_link_options(-fsanitize=thread)
elseif (DECONZ_SANITIZE)
    message(FATAL_ERROR "DECONZ_SANITIZE is address, thread or empty")
endif ()

# The language rules, for our own targets only: vendor/ is compiled as it is.
function(deconz_target_rules target)
    if (MSVC)
        target_compile_options(${target} PRIVATE /W4 $<$<BOOL:${DECONZ_WERROR}>:/WX>)
    else ()
        target_compile_options(${target} PRIVATE -Wall -Wextra -pedantic -Wshadow -Wstrict-prototypes
            -Wmissing-prototypes $<$<BOOL:${DECONZ_WERROR}>:-Werror>)
    endif ()
endfunction()

# ---- vendor/: the owner's u_* libraries and the actor service, pinned in vendor/MANIFEST

# u_bstream and u_sstream as one library, which phoscon_zbstack links instead of its own copies
# (ZB_U_STREAMS_LIBRARY): the same pins, so each is linked once.
add_library(u_streams STATIC vendor/u_bstream/u_bstream.c vendor/u_sstream/u_sstream.c)
target_include_directories(u_streams PUBLIC vendor/u_bstream vendor/u_sstream)
file(COPY vendor/u_bstream/u_bstream.h vendor/u_sstream/u_sstream.h DESTINATION ${CMAKE_BINARY_DIR}/u_streams)

add_library(u_base64 STATIC vendor/u_base64/u_base64.c)
target_include_directories(u_base64 PUBLIC vendor/u_base64)

find_package(Threads REQUIRED)
if (WIN32)
    add_library(u_threads STATIC vendor/u_threads/u_threads_win32.c)
else ()
    add_library(u_threads STATIC vendor/u_threads/u_threads_pthreads.c)
endif ()
target_include_directories(u_threads PUBLIC vendor/u_threads)
target_link_libraries(u_threads PUBLIC Threads::Threads)

# AM_Alloc and AM_Free, which the service leaves to the application, are src/runtime/rt.c's.
add_library(am_service STATIC vendor/actor_model/am_service/am_service.c vendor/actor_model/am_service/am_message_rw.c)
target_include_directories(am_service PUBLIC vendor/actor_model)
target_compile_definitions(am_service PRIVATE AM_SERVICE_VERSION_MAJOR=0 AM_SERVICE_VERSION_MINOR=11 AM_SERVICE_VERSION_PATCH=9)
target_link_libraries(am_service PUBLIC u_threads)

# phoscon_zbstack, pinned and unpatched, a separate project: its libraries only, without its own sanitizers
# (ZB_SANITIZE, off when it is not the top level), since DECONZ_SANITIZE applies to it as to everything.
set(ZB_U_STREAMS_LIBRARY u_streams CACHE STRING "" FORCE)
set(ZB_U_STREAMS_INCLUDE_DIR ${CMAKE_BINARY_DIR}/u_streams CACHE PATH "" FORCE)
add_subdirectory(vendor/phoscon_zbstack EXCLUDE_FROM_ALL)

# CJ and the two of its extra/ utilities this tree declares in src/json/cj_ex.h
add_library(cj STATIC vendor/cj/cj.c src/json/cj_ex.c)
target_include_directories(cj PUBLIC vendor/cj src/json)

# SQLite on a static heap (src/store/sql.c gives it one), without extensions loaded at run time.
add_library(sqlite3 STATIC vendor/sqlite3/sqlite3.c)
target_include_directories(sqlite3 PUBLIC vendor/sqlite3)
target_compile_definitions(sqlite3 PUBLIC SQLITE_ENABLE_MEMSYS5 SQLITE_OMIT_LOAD_EXTENSION SQLITE_DQS=0)

# ---- src/: one library per layer, each linking only the layers below it

add_library(deconz_base STATIC src/base/dc_mem.c src/base/arena.c src/base/u_bstream_ex.c src/base/u_sstream_ex.c src/base/u_base64_ex.c src/base/dc_str.c src/base/dc_atom.c src/base/dc_digest.c src/base/dc_time.c src/base/dc_text_pool.c src/base/dc_id_set.c src/base/dc_deadline.c src/base/dc_window.c)
target_include_directories(deconz_base PUBLIC src/base)
target_compile_definitions(deconz_base PUBLIC DC_SIZES_HEADER="dc_sizes_${DECONZ_SYSTEM_RAM_MB}mb.h")
target_link_libraries(deconz_base PUBLIC u_streams u_base64)
deconz_target_rules(deconz_base)

if (WIN32)
    add_library(deconz_platform STATIC src/platform/pl_win32.c src/platform/pl_math.c src/platform/pl_path.c src/platform/pl_net_win32.c src/platform/u_threads_ex_win32.c)
else ()
    add_library(deconz_platform STATIC src/platform/pl_posix.c src/platform/pl_process_posix.c src/platform/pl_math.c src/platform/pl_path.c src/platform/pl_net_posix.c src/platform/u_threads_ex_posix.c)
endif ()
target_include_directories(deconz_platform PUBLIC src/platform)
target_link_libraries(deconz_platform PUBLIC deconz_base u_threads)
if (UNIX AND NOT APPLE)
    target_link_libraries(deconz_platform PUBLIC m)   # pl_math.c
endif ()
target_link_libraries(deconz_platform PUBLIC ${CMAKE_DL_LIBS})   # Pl_LibraryOpen
deconz_target_rules(deconz_platform)

add_library(deconz_sun STATIC src/sun/sun.c)
target_include_directories(deconz_sun PUBLIC src/sun)
target_link_libraries(deconz_sun PUBLIC deconz_platform deconz_base)
deconz_target_rules(deconz_sun)

add_library(deconz_json STATIC src/json/json_write.c src/json/json_parse.c src/json/json_canon.c src/json/json_keys.c)
target_include_directories(deconz_json PUBLIC src/json)
target_link_libraries(deconz_json PUBLIC deconz_platform cj)
deconz_target_rules(deconz_json)

add_library(deconz_log STATIC src/log/dc_log_ring.c src/log/dc_log.c)
target_include_directories(deconz_log PUBLIC src/log)
target_link_libraries(deconz_log PUBLIC deconz_platform u_streams u_threads)
deconz_target_rules(deconz_log)

# OpenSSL 4 or 3 opened at run time, no OpenSSL at build time; TLS and scrypt on it
add_library(deconz_openssl STATIC src/openssl/openssl.c)
target_include_directories(deconz_openssl PUBLIC src/openssl)
target_link_libraries(deconz_openssl PUBLIC deconz_platform)
deconz_target_rules(deconz_openssl)

add_library(deconz_tls STATIC src/tls/tls_openssl.c)
target_include_directories(deconz_tls PUBLIC src/tls)
target_link_libraries(deconz_tls PUBLIC deconz_openssl deconz_platform)
deconz_target_rules(deconz_tls)

add_library(deconz_crypto STATIC src/crypto/crypto_scrypt.c)
target_include_directories(deconz_crypto PUBLIC src/crypto)
target_link_libraries(deconz_crypto PUBLIC deconz_openssl deconz_platform deconz_base)
deconz_target_rules(deconz_crypto)

add_library(deconz_runtime STATIC src/runtime/rt.c src/runtime/timer_table.c src/runtime/timer.c src/runtime/lifecycle.c src/runtime/stats.c)
target_include_directories(deconz_runtime PUBLIC src/runtime)
target_link_libraries(deconz_runtime PUBLIC deconz_log am_service)
deconz_target_rules(deconz_runtime)

add_library(deconz_http STATIC src/http/http_parse.c src/http/http_answer.c src/http/http_ws.c src/http/http_events.c src/http/http_store.c src/http/http_conn.c src/http/http_files.c src/http/http_root.c src/http/http_msg.c src/http/http_view.c src/http/http_actor.c)
target_include_directories(deconz_http PUBLIC src/http)

target_link_libraries(deconz_http PUBLIC deconz_runtime deconz_json u_streams)
deconz_target_rules(deconz_http)

add_library(deconz_graphics STATIC src/graphics/graphics_check.c src/graphics/graphics_files.c)
target_include_directories(deconz_graphics PUBLIC src/graphics)
target_link_libraries(deconz_graphics PUBLIC deconz_platform deconz_base)
deconz_target_rules(deconz_graphics)

# SSDP and /description.xml, an actor of their own
add_library(deconz_discovery STATIC src/discovery/discovery_ssdp.c src/discovery/discovery_msg.c src/discovery/discovery_actor.c)
target_include_directories(deconz_discovery PUBLIC src/discovery)
target_link_libraries(deconz_discovery PUBLIC deconz_http)
deconz_target_rules(deconz_discovery)

add_library(deconz_store STATIC src/store/sql.c src/store/store.c)
target_include_directories(deconz_store PUBLIC src/store)
target_link_libraries(deconz_store PUBLIC deconz_runtime PRIVATE sqlite3)
deconz_target_rules(deconz_store)

add_library(deconz_zigbee STATIC src/zigbee/zigbee_requests.c src/zigbee/zigbee.c src/zigbee/zigbee_msg.c src/zigbee/zigbee_state_db.c src/zigbee/zigbee_save.c src/zigbee/zigbee_db_sync.c src/zigbee/zigbee_rcp.c src/zigbee/zigbee_channel.c src/zigbee/zigbee_permit.c src/zigbee/zigbee_actor.c)
target_include_directories(deconz_zigbee PUBLIC src/zigbee)
target_link_libraries(deconz_zigbee PUBLIC deconz_store deconz_zdp zb_stack)
deconz_target_rules(deconz_zigbee)

add_library(deconz_js STATIC src/js/js_lex.c src/js/js_parse.c src/js/js_value.c src/js/js_native.c src/js/js_run.c)
target_include_directories(deconz_js PUBLIC src/js)
target_link_libraries(deconz_js PUBLIC deconz_platform)
deconz_target_rules(deconz_js)

add_library(deconz_ddf STATIC src/ddf/ddf_index.c src/ddf/ddf_compile.c src/ddf/ddf_reader.c src/ddf/ddf_load.c
            src/ddf/ddf_scan.c src/ddf/ddf_quirks.c)
target_include_directories(deconz_ddf PUBLIC src/ddf)
target_link_libraries(deconz_ddf PUBLIC deconz_js deconz_json deconz_zcl deconz_http)
deconz_target_rules(deconz_ddf)

add_library(deconz_zcl STATIC src/zcl/zcl_codec.c)
target_include_directories(deconz_zcl PUBLIC src/zcl)
target_link_libraries(deconz_zcl PUBLIC deconz_base)
deconz_target_rules(deconz_zcl)

add_library(deconz_zdp STATIC src/zdp/zdp_codec.c)
target_include_directories(deconz_zdp PUBLIC src/zdp)
target_link_libraries(deconz_zdp PUBLIC deconz_base)
deconz_target_rules(deconz_zdp)

add_library(deconz_model STATIC src/model/model_item.c src/model/model_uid.c src/model/model_db.c src/model/model_db_group.c src/model/model_db_config.c src/model/model_db_rule.c src/model/model_db_resourcelink.c src/model/model_db_alarm.c src/model/model_db_sensor.c src/model/model_group.c src/model/model_scene.c src/model/model_resourcelink.c src/model/model_rest_id.c src/model/model_virtual.c src/model/model_neighbor.c src/model/model.c src/model/model_restore.c src/model/model_device.c)
target_include_directories(deconz_model PUBLIC src/model)
target_link_libraries(deconz_model PUBLIC deconz_zcl deconz_zdp deconz_store deconz_json)
deconz_target_rules(deconz_model)

add_library(deconz_apsde STATIC src/apsde/apsde.c)
target_include_directories(deconz_apsde PUBLIC src/apsde)
target_link_libraries(deconz_apsde PUBLIC deconz_model deconz_zigbee)
deconz_target_rules(deconz_apsde)

add_library(deconz_zdp_mgmt_lqi STATIC src/zdp/zdp_mgmt_lqi.c)
target_include_directories(deconz_zdp_mgmt_lqi PUBLIC src/zdp)
target_link_libraries(deconz_zdp_mgmt_lqi PUBLIC deconz_apsde deconz_model)
deconz_target_rules(deconz_zdp_mgmt_lqi)

add_library(deconz_device STATIC src/device/device.c src/device/interview.c src/device/bind_round.c src/device/item_read.c src/device/state_change.c src/device/device_interview.c src/device/device_match.c src/device/device_bind.c src/device/device_read.c src/device/device_change.c src/device/device_parse.c src/device/device_tag.c src/device/device_stamp.c src/device/device_sensor.c)
target_include_directories(deconz_device PUBLIC src/device)
target_link_libraries(deconz_device PUBLIC deconz_model deconz_apsde deconz_ddf)
deconz_target_rules(deconz_device)

add_library(deconz_rule STATIC src/rule/rule.c)
target_include_directories(deconz_rule PUBLIC src/rule)
target_link_libraries(deconz_rule PUBLIC deconz_model deconz_json deconz_base)
deconz_target_rules(deconz_rule)

add_library(deconz_schedule STATIC src/schedule/schedule.c)
target_include_directories(deconz_schedule PUBLIC src/schedule)
target_link_libraries(deconz_schedule PUBLIC deconz_model deconz_json deconz_base)
deconz_target_rules(deconz_schedule)

add_library(deconz_alarm STATIC src/alarm/alarm.c)
target_include_directories(deconz_alarm PUBLIC src/alarm)
target_link_libraries(deconz_alarm PUBLIC deconz_model deconz_zcl deconz_base)
deconz_target_rules(deconz_alarm)

add_library(deconz_group STATIC src/group/group.c)
target_include_directories(deconz_group PUBLIC src/group)
target_link_libraries(deconz_group PUBLIC deconz_model deconz_apsde)
deconz_target_rules(deconz_group)

add_library(deconz_zcl_server STATIC src/zcl_server/zcl_server.c)
target_include_directories(deconz_zcl_server PUBLIC src/zcl_server)
target_link_libraries(deconz_zcl_server PUBLIC deconz_model deconz_apsde deconz_ddf)
deconz_target_rules(deconz_zcl_server)

add_library(deconz_api_path STATIC src/api_path/api_path.c)
target_include_directories(deconz_api_path PUBLIC src/api_path)
target_link_libraries(deconz_api_path PUBLIC deconz_model deconz_http)
deconz_target_rules(deconz_api_path)

add_library(deconz_api_state STATIC src/api_state/api_state.c)
target_include_directories(deconz_api_state PUBLIC src/api_state)
target_link_libraries(deconz_api_state PUBLIC deconz_device deconz_group deconz_rule deconz_schedule deconz_alarm deconz_model deconz_api_path)
deconz_target_rules(deconz_api_state)

add_library(deconz_api_write STATIC src/api_write/api_write.c src/api_write/api_write_light.c src/api_write/api_write_values.c src/api_write/api_write_light_config.c src/api_write/api_write_light_name.c src/api_write/api_write_covering.c src/api_write/api_write_warning.c
            src/api_write/api_write_group.c src/api_write/api_write_scene.c
            src/api_write/api_write_sensor.c src/api_write/api_write_rule.c
            src/api_write/api_write_schedule.c src/api_write/api_write_resourcelink.c src/api_write/api_write_alarm.c src/api_write/api_write_config.c
            src/api_write/api_write_route.c)
target_include_directories(deconz_api_write PUBLIC src/api_write)
target_link_libraries(deconz_api_write PUBLIC deconz_device deconz_group deconz_rule deconz_schedule deconz_alarm deconz_model
                      deconz_json deconz_api_path deconz_api_state)
deconz_target_rules(deconz_api_write)

add_library(deconz_core STATIC src/core/core_actor.c src/core/core.c src/core/core_events.c src/core/core_write.c src/core/core_db_sync.c src/core/core_keypad.c src/core/core_daylight.c src/core/core_log.c)
target_include_directories(deconz_core PUBLIC src/core)
target_link_libraries(deconz_core PUBLIC deconz_sun deconz_device deconz_zdp_mgmt_lqi deconz_zcl_server deconz_group deconz_schedule deconz_alarm deconz_rule
                      deconz_api_write deconz_crypto)
deconz_target_rules(deconz_core)

add_library(deconz_webapp STATIC src/webapp/stats_json.c src/webapp/stats_actor.c)
target_include_directories(deconz_webapp PUBLIC src/webapp)
target_link_libraries(deconz_webapp PUBLIC deconz_core deconz_http deconz_rest)
deconz_target_rules(deconz_webapp)

# this tree's generic commands and items, built into the program (cmake/embed_files.cmake)
file(GLOB DECONZ_COMMAND_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/devices/generic/commands/*)
add_custom_command(
    OUTPUT ${PROJECT_BINARY_DIR}/ddf_commands_files.c
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}/devices/generic/commands
            -DOUT=${PROJECT_BINARY_DIR}/ddf_commands_files.c -DHEADER=ddf_commands.h -DFUNCTION=DdfCommandFiles
            -P ${PROJECT_SOURCE_DIR}/cmake/embed_files.cmake
    DEPENDS ${DECONZ_COMMAND_FILES} ${PROJECT_SOURCE_DIR}/cmake/embed_files.cmake
    COMMENT "the generic commands")

# this tree's function files, DDF functions as scripts
file(GLOB DECONZ_FUNCTION_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/devices/generic/functions/*)
add_custom_command(
    OUTPUT ${PROJECT_BINARY_DIR}/ddf_functions_files.c
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}/devices/generic/functions
            -DOUT=${PROJECT_BINARY_DIR}/ddf_functions_files.c -DHEADER=ddf_functions.h -DFUNCTION=DdfFunctionFiles
            -P ${PROJECT_SOURCE_DIR}/cmake/embed_files.cmake
    DEPENDS ${DECONZ_FUNCTION_FILES} ${PROJECT_SOURCE_DIR}/cmake/embed_files.cmake
    COMMENT "the function files")

# this tree's vendor quirks, what the coordinator answers a device unlike every other
file(GLOB DECONZ_QUIRK_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/devices/quirks/*)
add_custom_command(
    OUTPUT ${PROJECT_BINARY_DIR}/ddf_quirks_files.c
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}/devices/quirks
            -DOUT=${PROJECT_BINARY_DIR}/ddf_quirks_files.c -DHEADER=ddf_quirks.h -DFUNCTION=DdfQuirkFiles
            -P ${PROJECT_SOURCE_DIR}/cmake/embed_files.cmake
    DEPENDS ${DECONZ_QUIRK_FILES} ${PROJECT_SOURCE_DIR}/cmake/embed_files.cmake
    COMMENT "the vendor quirks")

file(GLOB DECONZ_ITEM_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/devices/generic/items/*)
add_custom_command(
    OUTPUT ${PROJECT_BINARY_DIR}/ddf_items_files.c
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}/devices/generic/items
            -DOUT=${PROJECT_BINARY_DIR}/ddf_items_files.c -DHEADER=ddf_items.h -DFUNCTION=DdfItemFiles
            -P ${PROJECT_SOURCE_DIR}/cmake/embed_files.cmake
    DEPENDS ${DECONZ_ITEM_FILES} ${PROJECT_SOURCE_DIR}/cmake/embed_files.cmake
    COMMENT "the generic items")

file(GLOB DECONZ_RESOURCE_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/devices/generic/resources/*)
add_custom_command(
    OUTPUT ${PROJECT_BINARY_DIR}/ddf_resources_files.c
    COMMAND ${CMAKE_COMMAND} -DROOT=${PROJECT_SOURCE_DIR}/devices/generic/resources
            -DOUT=${PROJECT_BINARY_DIR}/ddf_resources_files.c -DHEADER=ddf_items.h -DFUNCTION=DdfResourceFiles
            -P ${PROJECT_SOURCE_DIR}/cmake/embed_files.cmake
    DEPENDS ${DECONZ_RESOURCE_FILES} ${PROJECT_SOURCE_DIR}/cmake/embed_files.cmake
    COMMENT "the generic resources")

add_library(deconz_ddf_builtin STATIC ${PROJECT_BINARY_DIR}/ddf_commands_files.c src/ddf/ddf_commands.c
            ${PROJECT_BINARY_DIR}/ddf_items_files.c ${PROJECT_BINARY_DIR}/ddf_resources_files.c src/ddf/ddf_items.c
            ${PROJECT_BINARY_DIR}/ddf_quirks_files.c src/ddf/ddf_quirk_files.c
            ${PROJECT_BINARY_DIR}/ddf_functions_files.c src/ddf/ddf_functions.c)
target_include_directories(deconz_ddf_builtin PUBLIC src/ddf)
target_link_libraries(deconz_ddf_builtin PUBLIC deconz_ddf deconz_http)
deconz_target_rules(deconz_ddf_builtin)

add_library(deconz_rest STATIC src/rest/rest_route.c src/rest/rest_api.c src/rest/rest_devices_api.c src/rest/rest_keys.c src/rest/rest_devices.c src/rest/rest_config_api.c src/rest/rest_id.c src/rest/rest_resource_json.c src/rest/rest_lights.c src/rest/rest_lights_api.c src/rest/rest_sensors.c src/rest/rest_sensors_api.c src/rest/rest_groups.c src/rest/rest_groups_api.c src/rest/rest_schedules.c src/rest/rest_schedules_api.c src/rest/rest_resourcelinks.c src/rest/rest_resourcelinks_api.c src/rest/rest_alarmsystems.c src/rest/rest_alarmsystems_api.c src/rest/rest_rules.c src/rest/rest_rules_api.c src/rest/rest_aps.c src/rest/rest_events.c src/rest/rest_socket.c src/rest/rest_graphics_api.c src/rest/rest_actor.c)
target_include_directories(deconz_rest PUBLIC src/rest)
target_link_libraries(deconz_rest PUBLIC deconz_core deconz_http deconz_discovery deconz_graphics deconz_store)
deconz_target_rules(deconz_rest)

# the program's own files, its web app and its graphic files, where an install puts them and
# where the program looks for them by default
set(DECONZ_DATA_DIR "" CACHE PATH "the program's own files, webapp/ and graphics/; empty: <prefix>/share/deconz-p4")

if (DECONZ_DATA_DIR)
    set(DECONZ_DATA_PATH ${DECONZ_DATA_DIR})
else ()
    set(DECONZ_DATA_PATH ${CMAKE_INSTALL_PREFIX}/share/deconz-p4)
endif ()

add_library(deconz_app STATIC src/app/sup.c src/app/supervisor.c src/app/args.c src/app/app_setup.c)
target_include_directories(deconz_app PUBLIC src/app)
target_compile_definitions(deconz_app PRIVATE DECONZ_DATA_DIR="${DECONZ_DATA_PATH}")
target_link_libraries(deconz_app PUBLIC deconz_core deconz_webapp deconz_ddf_builtin deconz_rest)
deconz_target_rules(deconz_app)

add_executable(deconz src/app/main.c)
target_compile_definitions(deconz PRIVATE DECONZ_VERSION="${PROJECT_VERSION}" DECONZ_DATA_DIR="${DECONZ_DATA_PATH}")
target_link_libraries(deconz PRIVATE deconz_app)
deconz_target_rules(deconz)

install(TARGETS deconz RUNTIME DESTINATION bin)
install(DIRECTORY webapp/ DESTINATION ${DECONZ_DATA_PATH}/webapp
        REGEX "webapp/test$" EXCLUDE REGEX "/[.][^/]*$" EXCLUDE)
install(DIRECTORY graphics/ DESTINATION ${DECONZ_DATA_PATH}/graphics FILES_MATCHING PATTERN "*.grph")

enable_testing()
add_subdirectory(test)
add_subdirectory(tools/vgor)
