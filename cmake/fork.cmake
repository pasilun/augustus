# Empire fork: all fork sources and tests are declared here, so CMakeLists.txt only needs
# one include() and one ${FORK_FILES} line. Keeps upstream merges small.

set(FORK_FILES
    ${PROJECT_SOURCE_DIR}/src/fork/ai.c
    ${PROJECT_SOURCE_DIR}/src/fork/chronicle.c
    ${PROJECT_SOURCE_DIR}/src/fork/citizens.c
    ${PROJECT_SOURCE_DIR}/src/fork/citizen_finder.c
    ${PROJECT_SOURCE_DIR}/src/fork/citizen_finder_rules.c
    ${PROJECT_SOURCE_DIR}/src/fork/debug.c
    ${PROJECT_SOURCE_DIR}/src/fork/features.c
    ${PROJECT_SOURCE_DIR}/src/fork/holdings.c
    ${PROJECT_SOURCE_DIR}/src/fork/town_rules.c
    ${PROJECT_SOURCE_DIR}/src/fork/town_plan.c
    ${PROJECT_SOURCE_DIR}/src/fork/holdings_ui.c
    ${PROJECT_SOURCE_DIR}/src/fork/debug_parse.c
    ${PROJECT_SOURCE_DIR}/src/fork/playlog.c
    ${PROJECT_SOURCE_DIR}/src/fork/playlog_line.c
    ${PROJECT_SOURCE_DIR}/src/fork/screencheck.c
    ${PROJECT_SOURCE_DIR}/src/fork/simulate.c
    ${PROJECT_SOURCE_DIR}/src/fork/holding_sim.c
    ${PROJECT_SOURCE_DIR}/src/fork/holding_proto.c
    ${PROJECT_SOURCE_DIR}/src/fork/holding_child.c
    ${PROJECT_SOURCE_DIR}/src/fork/holding_proc.c
    ${PROJECT_SOURCE_DIR}/src/fork/oldcity.c
    ${PROJECT_SOURCE_DIR}/src/fork/oldcity_plan.c
    ${PROJECT_SOURCE_DIR}/src/fork/oldcity_victory.c
    ${PROJECT_SOURCE_DIR}/src/fork/citizens_record.c
    ${PROJECT_SOURCE_DIR}/src/fork/citizens_rules.c
    ${PROJECT_SOURCE_DIR}/src/fork/emperor.c
    ${PROJECT_SOURCE_DIR}/src/fork/emperor_rules.c
    ${PROJECT_SOURCE_DIR}/src/fork/fork.c
    ${PROJECT_SOURCE_DIR}/src/fork/letter.c
    ${PROJECT_SOURCE_DIR}/src/fork/meta.c
    ${PROJECT_SOURCE_DIR}/src/fork/reply.c
    ${PROJECT_SOURCE_DIR}/src/fork/save_ext.c
    ${PROJECT_SOURCE_DIR}/src/fork/selftest.c
    ${PROJECT_SOURCE_DIR}/src/fork/spend_meter.c
    ${PROJECT_SOURCE_DIR}/src/fork/text.c
    ${PROJECT_SOURCE_DIR}/src/fork/voice.c
    ${PROJECT_SOURCE_DIR}/src/ai/budget.c
    ${PROJECT_SOURCE_DIR}/src/ai/log.c
    ${PROJECT_SOURCE_DIR}/src/ai/provider_llm.c
    ${PROJECT_SOURCE_DIR}/src/ai/provider_decisions.c
    ${PROJECT_SOURCE_DIR}/src/ai/provider_mock.c
    ${PROJECT_SOURCE_DIR}/src/ai/provider_replay.c
    ${PROJECT_SOURCE_DIR}/src/ai/request.c
    ${PROJECT_SOURCE_DIR}/src/ai/roles.c
    ${PROJECT_SOURCE_DIR}/src/ai/worker.c
    ${PROJECT_SOURCE_DIR}/ext/cJSON/cJSON.c
)

# libcurl for the network AI providers. Optional so upstream's other platforms keep building;
# without it the AI roles have no network provider and stay silent.
find_package(CURL)
find_package(Threads)
if(CURL_FOUND)
  list(APPEND FORK_FILES ${PROJECT_SOURCE_DIR}/src/ai/http_curl.c)
else()
  list(APPEND FORK_FILES ${PROJECT_SOURCE_DIR}/src/ai/http_none.c)
  message(STATUS "libcurl not found: the fork's AI providers are disabled")
endif()

option(FORK_BUILD_TESTS "Build the empire fork's unit tests (no game assets needed)" OFF)

# Called once at the end of CMakeLists.txt, after the game target exists: links the fork's
# libraries into the game and adds the tests.
# A macro, not a function: enable_testing() must run in the top-level scope
macro(fork_setup_targets)
  if(CURL_FOUND)
    target_link_libraries(${SHORT_NAME} CURL::libcurl)
  endif()
  if(Threads_FOUND)
    target_link_libraries(${SHORT_NAME} Threads::Threads)
  endif()
  if(FORK_BUILD_TESTS)
    enable_testing()
    add_executable(fork_tests
        ${PROJECT_SOURCE_DIR}/test/fork/main.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_save_ext.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_ai.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_m1.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_voice.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_decisions.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_citizens.c
        ${PROJECT_SOURCE_DIR}/src/fork/chronicle.c
        ${PROJECT_SOURCE_DIR}/src/fork/emperor_rules.c
        ${PROJECT_SOURCE_DIR}/src/fork/citizens_rules.c
        ${PROJECT_SOURCE_DIR}/src/fork/citizen_finder_rules.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_finder.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_tools.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_town.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_holding_v3.c
        ${PROJECT_SOURCE_DIR}/src/fork/holding_proto.c
        ${PROJECT_SOURCE_DIR}/src/fork/oldcity_plan.c
        ${PROJECT_SOURCE_DIR}/src/fork/town_rules.c
        ${PROJECT_SOURCE_DIR}/src/fork/town_plan.c
        ${PROJECT_SOURCE_DIR}/src/fork/debug_parse.c
        ${PROJECT_SOURCE_DIR}/src/fork/playlog_line.c
        ${PROJECT_SOURCE_DIR}/src/fork/citizens_record.c
        ${PROJECT_SOURCE_DIR}/src/fork/voice.c
        ${PROJECT_SOURCE_DIR}/src/fork/letter.c
        ${PROJECT_SOURCE_DIR}/src/fork/save_ext.c
        ${PROJECT_SOURCE_DIR}/src/fork/text.c
        ${PROJECT_SOURCE_DIR}/src/ai/budget.c
        ${PROJECT_SOURCE_DIR}/src/ai/log.c
        ${PROJECT_SOURCE_DIR}/src/ai/provider_llm.c
        ${PROJECT_SOURCE_DIR}/src/ai/provider_decisions.c
    ${PROJECT_SOURCE_DIR}/src/ai/provider_mock.c
        ${PROJECT_SOURCE_DIR}/src/ai/provider_replay.c
        ${PROJECT_SOURCE_DIR}/src/ai/request.c
        ${PROJECT_SOURCE_DIR}/src/ai/roles.c
        ${PROJECT_SOURCE_DIR}/src/ai/worker.c
        ${PROJECT_SOURCE_DIR}/src/core/buffer.c
        ${PROJECT_SOURCE_DIR}/ext/cJSON/cJSON.c
    )
    target_include_directories(fork_tests PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/ext)
    target_link_libraries(fork_tests Threads::Threads)
    add_test(NAME fork_tests COMMAND fork_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  endif()
endmacro()
