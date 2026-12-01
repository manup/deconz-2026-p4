# The suites. Each level is a directory, each suite one
# executable registered with ctest under its level's label.

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_library(deconz_harness STATIC harness/harness.c harness/harness_atoms.c)
target_include_directories(deconz_harness PUBLIC harness)
target_link_libraries(deconz_harness PUBLIC deconz_base)
deconz_target_rules(deconz_harness)

add_library(deconz_harness_rest STATIC harness/harness_rest.c)
target_include_directories(deconz_harness_rest PUBLIC harness)
target_link_libraries(deconz_harness_rest PUBLIC deconz_harness deconz_rest)
deconz_target_rules(deconz_harness_rest)

add_library(deconz_harness_device STATIC harness/harness_device.c)
target_include_directories(deconz_harness_device PUBLIC harness)
target_link_libraries(deconz_harness_device PUBLIC deconz_ddf_builtin)
deconz_target_rules(deconz_harness_device)

# ---- unit: one module's core, no thread, no clock

function(deconz_unit_test name)
    add_executable(unit_${name} unit/${name}_test.c)
    target_link_libraries(unit_${name} PRIVATE deconz_harness ${ARGN})
    deconz_target_rules(unit_${name})
    add_test(NAME unit.${name} COMMAND unit_${name})
    set_tests_properties(unit.${name} PROPERTIES LABELS unit TIMEOUT 30)
endfunction()

deconz_unit_test(base deconz_base)
deconz_unit_test(json_parse deconz_json)
deconz_unit_test(dc_time deconz_base)
deconz_unit_test(dc_text_pool deconz_base)
deconz_unit_test(pl_math deconz_platform)
deconz_unit_test(pl_path deconz_platform)
deconz_unit_test(pl_net deconz_platform)
deconz_unit_test(discovery_ssdp deconz_discovery)
if (NOT WIN32)
    deconz_unit_test(pl_time deconz_platform)
endif ()
deconz_unit_test(pl_process deconz_platform)
deconz_unit_test(http_parse deconz_http)
deconz_unit_test(http_msg deconz_http)
deconz_unit_test(http_ws deconz_http)
deconz_unit_test(http_events deconz_http)
deconz_unit_test(http_store deconz_http)
deconz_unit_test(http_conn deconz_http)
deconz_unit_test(http_view deconz_http)
deconz_unit_test(http_files deconz_webapp)
add_executable(unit_stats_json unit/stats_json_test.c)
target_link_libraries(unit_stats_json PRIVATE deconz_harness deconz_webapp)
deconz_target_rules(unit_stats_json)
add_test(NAME unit.stats_json COMMAND unit_stats_json ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/webapp/snapshot.json)
set_tests_properties(unit.stats_json PROPERTIES LABELS unit TIMEOUT 30)
add_executable(unit_tls unit/tls_test.c)
target_link_libraries(unit_tls PRIVATE deconz_harness deconz_tls)
deconz_target_rules(unit_tls)
add_test(NAME unit.tls COMMAND unit_tls ${CMAKE_CURRENT_BINARY_DIR}/tls)
set_tests_properties(unit.tls PROPERTIES LABELS unit TIMEOUT 60)
# and once on each OpenSSL major this machine has, named, so both are tested where both are
foreach(major 3 4)
    find_file(DECONZ_LIBSSL_${major} NAMES libssl.${major}.dylib libssl.so.${major}
              HINTS /opt/homebrew/opt/openssl@${major}/lib /usr/local/opt/openssl@${major}/lib)
    if(DECONZ_LIBSSL_${major})
        string(REPLACE libssl libcrypto crypto ${DECONZ_LIBSSL_${major}})
        add_test(NAME unit.tls.openssl${major}
                 COMMAND unit_tls ${CMAKE_CURRENT_BINARY_DIR}/tls${major} ${DECONZ_LIBSSL_${major}} ${crypto}
                         "OpenSSL ${major}.")
        set_tests_properties(unit.tls.openssl${major} PROPERTIES LABELS unit TIMEOUT 60)
    endif()
endforeach()
deconz_unit_test(dc_log_ring deconz_log)
add_executable(unit_json_write unit/json_write_test.c)
target_link_libraries(unit_json_write PRIVATE deconz_harness deconz_json)
deconz_target_rules(unit_json_write)
add_test(NAME unit.json_write COMMAND unit_json_write ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/json/cases.txt
         ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/json/expected.txt)
set_tests_properties(unit.json_write PROPERTIES LABELS unit TIMEOUT 30)
deconz_unit_test(timer_table deconz_runtime)
deconz_unit_test(sup deconz_app)
deconz_unit_test(net_flow deconz_net)
deconz_unit_test(sql deconz_store)
deconz_unit_test(net_state_db deconz_net)
deconz_unit_test(args deconz_app)
deconz_unit_test(net_rcp deconz_net)
deconz_unit_test(net_channel deconz_net)
deconz_unit_test(zdp_codec deconz_zdp)
deconz_unit_test(interview deconz_device)

add_executable(unit_zcl_codec unit/zcl_codec_test.c)
target_link_libraries(unit_zcl_codec PRIVATE deconz_harness deconz_zcl)
deconz_target_rules(unit_zcl_codec)
add_test(NAME unit.zcl_codec COMMAND unit_zcl_codec ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/zcl/strings.txt
                                                     ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/zcl/strings-expected.txt
                                                     ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/zcl/octets.txt
                                                     ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/zcl/octets-expected.txt)
set_tests_properties(unit.zcl_codec PROPERTIES LABELS unit TIMEOUT 30)
deconz_unit_test(bind_round deconz_device)
deconz_unit_test(item_read deconz_device)
deconz_unit_test(state_change deconz_device)
deconz_unit_test(model_keep deconz_model)
deconz_unit_test(model_group deconz_model)
deconz_unit_test(model_scene deconz_model)
deconz_unit_test(model_resourcelink deconz_model)
deconz_unit_test(model_virtual deconz_model)
deconz_unit_test(model_rest_id deconz_model)
deconz_unit_test(model_neighbor deconz_model)
deconz_unit_test(core_aps deconz_core)
deconz_unit_test(model_uid deconz_model)
deconz_unit_test(device_tag deconz_device)
deconz_unit_test(model deconz_harness_device deconz_harness_rest)
deconz_unit_test(zcl_server deconz_zcl_server)
deconz_unit_test(rest deconz_rest)
deconz_unit_test(rest_id deconz_rest)
deconz_unit_test(rest_lights deconz_harness_rest)
deconz_unit_test(rest_config deconz_harness_rest)
deconz_unit_test(rest_routes deconz_rest)
deconz_unit_test(api_path deconz_api_path)
deconz_unit_test(rest_sensors deconz_harness_rest)
deconz_unit_test(api_write_light_config deconz_harness_rest)
deconz_unit_test(api_write_covering deconz_harness_rest)
deconz_unit_test(rest_groups deconz_harness_rest)
deconz_unit_test(rest_rules deconz_harness_rest)
deconz_unit_test(rest_schedules deconz_harness_rest)
deconz_unit_test(rest_resourcelinks deconz_rest)
deconz_unit_test(core_daylight deconz_core)
deconz_unit_test(core_gateway deconz_core)
deconz_unit_test(core_action deconz_core)
deconz_unit_test(group deconz_group)
deconz_unit_test(json_canon deconz_json)
deconz_unit_test(json_keys deconz_json)
deconz_unit_test(schedule deconz_schedule)
deconz_unit_test(rule deconz_rule)
deconz_unit_test(api_state deconz_api_state)
deconz_unit_test(api_write deconz_api_write)
deconz_unit_test(api_write_resourcelink deconz_api_write)
deconz_unit_test(rest_aps deconz_rest)
deconz_unit_test(ddf_index deconz_ddf)
deconz_unit_test(ddf_quirks deconz_ddf_builtin)

add_executable(unit_function_scripts unit/function_scripts_test.c)
target_link_libraries(unit_function_scripts PRIVATE deconz_harness deconz_ddf_builtin deconz_device)
deconz_target_rules(unit_function_scripts)
add_test(NAME unit.function_scripts COMMAND unit_function_scripts ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/zcl/xiaomi.txt
                                                                ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/zcl/xiaomi-expected.txt)
set_tests_properties(unit.function_scripts PROPERTIES LABELS unit TIMEOUT 30)

add_executable(unit_ddf_compile unit/ddf_compile_test.c)
target_link_libraries(unit_ddf_compile PRIVATE deconz_harness deconz_ddf)
deconz_target_rules(unit_ddf_compile)
add_test(NAME unit.ddf_compile COMMAND unit_ddf_compile ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/ddf/ledvance/ledvance_plug_eu_em_t.json)
set_tests_properties(unit.ddf_compile PROPERTIES LABELS unit TIMEOUT 30)

# the interpreter held to legacy's Duktape (test/fixtures/js/README.md)
add_executable(unit_js unit/js_test.c)
target_link_libraries(unit_js PRIVATE deconz_harness deconz_js)
deconz_target_rules(unit_js)
add_test(NAME unit.js COMMAND unit_js ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/js/cases.txt
                                      ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/js/expected.txt)
set_tests_properties(unit.js PROPERTIES LABELS unit TIMEOUT 30)

# an item set as legacy's ResourceItem::setValue sets it under Qt (test/fixtures/items/README.md)
add_executable(unit_model_item unit/model_item_test.c)
target_link_libraries(unit_model_item PRIVATE deconz_harness deconz_model)
deconz_target_rules(unit_model_item)
add_test(NAME unit.model_item COMMAND unit_model_item ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/items/setvalue.txt
                                                      ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/items/setvalue-expected.txt)
set_tests_properties(unit.model_item PROPERTIES LABELS unit TIMEOUT 30)

# every script of legacy's DDFs, against the same scripted hosts as legacy's Duktape
add_executable(unit_js_corpus unit/js_corpus_test.c)
target_link_libraries(unit_js_corpus PRIVATE deconz_harness deconz_js)
deconz_target_rules(unit_js_corpus)
add_test(NAME unit.js_corpus COMMAND unit_js_corpus ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/js/corpus.txt
                                                    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/js/corpus-expected.txt)
set_tests_properties(unit.js_corpus PROPERTIES LABELS unit TIMEOUT 60)

# the DDF scan reads real DDFs, test/fixtures/ddf (its README.md says from where)
add_executable(unit_ddf_scan unit/ddf_scan_test.c)
target_link_libraries(unit_ddf_scan PRIVATE deconz_harness deconz_ddf_builtin deconz_model)
deconz_target_rules(unit_ddf_scan)
add_test(NAME unit.ddf_scan COMMAND unit_ddf_scan ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/ddf)
set_tests_properties(unit.ddf_scan PROPERTIES LABELS unit TIMEOUT 30)

# a DDF compiled when it is asked for, from a copy of the fixtures it changes
add_executable(unit_ddf_load unit/ddf_load_test.c)
target_link_libraries(unit_ddf_load PRIVATE deconz_harness deconz_ddf_builtin)
deconz_target_rules(unit_ddf_load)
add_test(NAME unit.ddf_load COMMAND unit_ddf_load ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/ddf ${CMAKE_CURRENT_BINARY_DIR}/ddf_load)
set_tests_properties(unit.ddf_load PROPERTIES LABELS unit TIMEOUT 30)

# ---- sim: the network against simulated devices, on one thread on the suite's own time

add_library(deconz_sim STATIC sim/sim.c)
target_include_directories(deconz_sim PUBLIC sim)
target_link_libraries(deconz_sim PUBLIC zb_stack zb_loopback deconz_base)
deconz_target_rules(deconz_sim)

add_executable(sim_net sim/net_sim_test.c)
target_link_libraries(sim_net PRIVATE deconz_harness deconz_sim deconz_net deconz_zdp)
deconz_target_rules(sim_net)
add_test(NAME sim.net COMMAND sim_net)
set_tests_properties(sim.net PROPERTIES LABELS sim TIMEOUT 120)

# the simulated devices, on a loopback radio or an RCP
add_library(deconz_devices STATIC devices/dev_device.c devices/dev_ledvance_plug.c devices/dev_ikea_rodret.c)
target_include_directories(deconz_devices PUBLIC devices)
target_link_libraries(deconz_devices PUBLIC zb_stack deconz_base)
deconz_target_rules(deconz_devices)

# a DDF directory read as deconz reads it, for the corpus
add_executable(ddfscan tools/ddfscan_main.c)
target_link_libraries(ddfscan PRIVATE deconz_harness deconz_ddf_builtin)
deconz_target_rules(ddfscan)

add_executable(devsim devices/dev_main.c)
target_link_libraries(devsim PRIVATE deconz_devices deconz_net deconz_store)
deconz_target_rules(devsim)

add_executable(sim_devices sim/devices_sim_test.c)
target_link_libraries(sim_devices PRIVATE deconz_harness deconz_sim deconz_devices deconz_net deconz_zdp)
deconz_target_rules(sim_devices)
add_test(NAME sim.devices COMMAND sim_devices)
set_tests_properties(sim.devices PROPERTIES LABELS sim TIMEOUT 120)

add_executable(sim_model sim/model_sim_test.c)
target_link_libraries(sim_model PRIVATE deconz_harness deconz_harness_device deconz_harness_rest deconz_sim deconz_devices
                      deconz_ddf_builtin)
deconz_target_rules(sim_model)
add_test(NAME sim.model COMMAND sim_model ${CMAKE_CURRENT_SOURCE_DIR}/fixtures/ddf)
set_tests_properties(sim.model PROPERTIES LABELS sim TIMEOUT 240)

# ---- integration: actors on the real runtime and its threads, in one process

add_executable(integration_lifecycle integration/lifecycle_test.c)
target_link_libraries(integration_lifecycle PRIVATE deconz_harness deconz_app)
deconz_target_rules(integration_lifecycle)

foreach (scenario ordered silent failed)
    add_test(NAME integration.lifecycle.${scenario} COMMAND integration_lifecycle ${scenario})
    set_tests_properties(integration.lifecycle.${scenario} PROPERTIES LABELS integration TIMEOUT 10)
endforeach ()

add_executable(integration_atoms integration/atoms_test.c)
target_link_libraries(integration_atoms PRIVATE deconz_harness deconz_platform)
deconz_target_rules(integration_atoms)
add_test(NAME integration.atoms COMMAND integration_atoms)
set_tests_properties(integration.atoms PROPERTIES LABELS integration TIMEOUT 20)

add_executable(integration_http_store integration/http_store_test.c)
target_link_libraries(integration_http_store PRIVATE deconz_harness deconz_http)
deconz_target_rules(integration_http_store)
add_test(NAME integration.http_store COMMAND integration_http_store)
set_tests_properties(integration.http_store PROPERTIES LABELS integration TIMEOUT 30)

add_executable(integration_http_actor integration/http_actor_test.c)
target_link_libraries(integration_http_actor PRIVATE deconz_harness deconz_app)
deconz_target_rules(integration_http_actor)
add_test(NAME integration.http_actor COMMAND integration_http_actor)
set_tests_properties(integration.http_actor PROPERTIES LABELS integration TIMEOUT 30)

add_executable(integration_discovery integration/discovery_test.c)
target_link_libraries(integration_discovery PRIVATE deconz_harness deconz_app)
deconz_target_rules(integration_discovery)
add_test(NAME integration.discovery COMMAND integration_discovery)
set_tests_properties(integration.discovery PROPERTIES LABELS integration TIMEOUT 30)

add_executable(integration_rest_actor integration/rest_actor_test.c)
target_link_libraries(integration_rest_actor PRIVATE deconz_harness deconz_app)
deconz_target_rules(integration_rest_actor)
add_test(NAME integration.rest_actor COMMAND integration_rest_actor ${CMAKE_CURRENT_BINARY_DIR}/integration_rest_actor.db)
set_tests_properties(integration.rest_actor PROPERTIES LABELS integration TIMEOUT 30)

add_executable(integration_net_actor integration/net_actor_test.c)
target_link_libraries(integration_net_actor PRIVATE deconz_harness deconz_app deconz_sim)
deconz_target_rules(integration_net_actor)
add_test(NAME integration.net_actor COMMAND integration_net_actor)
set_tests_properties(integration.net_actor PROPERTIES LABELS integration TIMEOUT 20)

add_executable(integration_core_actor integration/core_actor_test.c)
target_link_libraries(integration_core_actor PRIVATE deconz_harness deconz_app)
deconz_target_rules(integration_core_actor)
set(MODEL_ACTOR_DB ${CMAKE_CURRENT_BINARY_DIR}/integration_core_actor.db)
add_test(NAME integration.core_actor.first COMMAND integration_core_actor first ${MODEL_ACTOR_DB})
add_test(NAME integration.core_actor.second COMMAND integration_core_actor second ${MODEL_ACTOR_DB})
set_tests_properties(integration.core_actor.first PROPERTIES FIXTURES_SETUP model_actor_kept)
set_tests_properties(integration.core_actor.second PROPERTIES FIXTURES_REQUIRED model_actor_kept)
set_tests_properties(integration.core_actor.first integration.core_actor.second
    PROPERTIES LABELS integration TIMEOUT 20 RESOURCE_LOCK model_actor_db)

add_executable(integration_store integration/store_test.c)
target_link_libraries(integration_store PRIVATE deconz_harness deconz_app)
deconz_target_rules(integration_store)
add_test(NAME integration.store COMMAND integration_store ${CMAKE_CURRENT_BINARY_DIR}/integration_store.db)
set_tests_properties(integration.store PROPERTIES LABELS integration TIMEOUT 20)

# Network 0 kept in the store across three runs of the process on one file, in order
add_executable(integration_net_store integration/net_store_test.c)
target_link_libraries(integration_net_store PRIVATE deconz_harness deconz_app deconz_sim)
deconz_target_rules(integration_net_store)
set(NET_STORE_DB ${CMAKE_CURRENT_BINARY_DIR}/integration_net_store.db)
add_test(NAME integration.net_store.first COMMAND integration_net_store first ${NET_STORE_DB})
add_test(NAME integration.net_store.second COMMAND integration_net_store second ${NET_STORE_DB})
add_test(NAME integration.net_store.damaged COMMAND integration_net_store damaged ${NET_STORE_DB})
set_tests_properties(integration.net_store.first PROPERTIES FIXTURES_SETUP net_store_kept)
set_tests_properties(integration.net_store.second PROPERTIES FIXTURES_REQUIRED net_store_kept FIXTURES_SETUP net_store_second)
set_tests_properties(integration.net_store.damaged PROPERTIES FIXTURES_REQUIRED "net_store_kept;net_store_second")
set_tests_properties(integration.net_store.first integration.net_store.second integration.net_store.damaged
    PROPERTIES LABELS integration TIMEOUT 20 RESOURCE_LOCK net_store_db)

# The process itself: its options, its signals, its stop and its exit codes, always on a data
# directory of its own and without an RCP
if (NOT WIN32)
    foreach (scenario sigterm sigint legacy webapp pins delete unknown channel help version)
        add_test(NAME integration.process.${scenario}
            COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/integration/process_test.py $<TARGET_FILE:deconz>
                ${CMAKE_CURRENT_BINARY_DIR}/process_${scenario} ${scenario})
        set_tests_properties(integration.process.${scenario} PROPERTIES LABELS integration TIMEOUT 10)
    endforeach ()
endif ()

# ---- fuzz: libFuzzer targets; without DECONZ_FUZZ each runs its replay set in ctest

function(deconz_fuzz_target name)
    if (DECONZ_FUZZ)
        add_executable(fuzz_${name} fuzz/fuzz_${name}.c fuzz/fuzz_input.c)
        target_compile_options(fuzz_${name} PRIVATE -fsanitize=fuzzer)
        target_link_options(fuzz_${name} PRIVATE -fsanitize=fuzzer)
    else ()
        add_executable(fuzz_${name} fuzz/fuzz_${name}.c fuzz/fuzz_input.c fuzz/fuzz_replay.c)
    endif ()

    target_include_directories(fuzz_${name} PRIVATE fuzz)
    target_link_libraries(fuzz_${name} PRIVATE ${ARGN})
    deconz_target_rules(fuzz_${name})

    if (NOT DECONZ_FUZZ)
        add_test(NAME fuzz.${name} COMMAND fuzz_${name})
        set_tests_properties(fuzz.${name} PROPERTIES LABELS fuzz TIMEOUT 60)
    endif ()
endfunction()

deconz_fuzz_target(sup deconz_app)
deconz_fuzz_target(arena deconz_base)
deconz_fuzz_target(u_sstream_ex deconz_base)
deconz_fuzz_target(dc_str deconz_base)
deconz_fuzz_target(dc_time deconz_base)
deconz_fuzz_target(dc_atom deconz_base)
deconz_fuzz_target(u_base64_ex deconz_base)
deconz_fuzz_target(dc_digest deconz_base)
deconz_fuzz_target(json_write deconz_json cj)
deconz_fuzz_target(http_parse deconz_http)
deconz_fuzz_target(http_ws deconz_http)
deconz_fuzz_target(http_events deconz_http)
deconz_fuzz_target(http_store deconz_http)
deconz_fuzz_target(http_conn deconz_http)
deconz_fuzz_target(discovery_ssdp deconz_discovery)
deconz_fuzz_target(timer_table deconz_runtime)
deconz_fuzz_target(net_flow deconz_net)
deconz_fuzz_target(net_msg deconz_net)
deconz_fuzz_target(net_state_db deconz_net)
deconz_fuzz_target(net_save deconz_net)
deconz_fuzz_target(args deconz_app)
deconz_fuzz_target(net_channel deconz_net)
deconz_fuzz_target(zdp_codec deconz_zdp)
deconz_fuzz_target(zcl_codec deconz_zcl)
deconz_fuzz_target(interview deconz_device)
deconz_fuzz_target(bind_round deconz_device)
deconz_fuzz_target(item_read deconz_device)
deconz_fuzz_target(state_change deconz_device)
deconz_fuzz_target(model_group deconz_model)
deconz_fuzz_target(device_parse deconz_device)
deconz_fuzz_target(ddf_index deconz_ddf)
deconz_fuzz_target(ddf_compile deconz_ddf)
deconz_fuzz_target(js deconz_js)

# ---- audit: the rules a machine can check

add_test(NAME audit.source COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/audit/source_audit.py ${PROJECT_SOURCE_DIR})
add_test(NAME audit.vendor COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/audit/vendor_audit.py ${PROJECT_SOURCE_DIR})
add_test(NAME audit.webapp COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/audit/webapp_audit.py ${PROJECT_SOURCE_DIR})
add_test(NAME audit.docs COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/docs/diagrams/all.py --names)
add_test(NAME audit.site COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/docs/site/build.py ${PROJECT_SOURCE_DIR}/docs --public --strict --repo https://example.invalid/p4/blob/main/ --out ${CMAKE_CURRENT_BINARY_DIR}/site)
set_tests_properties(audit.source audit.vendor audit.webapp audit.docs audit.site PROPERTIES LABELS audit)

# ---- webapp: the page's own modules under Node's runner, where a Node is found; the
# graphic files' CLI and the library it makes with them

find_program(DECONZ_NODE node)

if(DECONZ_NODE)
    add_test(NAME webapp.js COMMAND ${DECONZ_NODE} --test ${PROJECT_SOURCE_DIR}/webapp/test/)
    add_test(NAME tools.grph COMMAND ${DECONZ_NODE} --test ${PROJECT_SOURCE_DIR}/tools/grph/test/)
    set_tests_properties(webapp.js tools.grph PROPERTIES LABELS webapp TIMEOUT 60)
else()
    message(STATUS "no node: the webapp suite and the graphic files' CLI are not run")
endif()
