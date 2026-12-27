# Empire fork: all fork sources and tests are declared here, so CMakeLists.txt only needs
# one include() and one ${FORK_FILES} line. Keeps upstream merges small.

set(FORK_FILES
    ${PROJECT_SOURCE_DIR}/src/fork/ai.c
    ${PROJECT_SOURCE_DIR}/src/fork/playlog.c
    ${PROJECT_SOURCE_DIR}/src/fork/playlog_line.c
    ${PROJECT_SOURCE_DIR}/src/fork/screencheck.c
    ${PROJECT_SOURCE_DIR}/src/fork/absence.c
    ${PROJECT_SOURCE_DIR}/src/fork/attack.c
    ${PROJECT_SOURCE_DIR}/src/fork/attack_blue.c
    ${PROJECT_SOURCE_DIR}/src/fork/attackcheck.c
    ${PROJECT_SOURCE_DIR}/src/fork/controlcheck.c
    ${PROJECT_SOURCE_DIR}/src/fork/battlebench.c
    ${PROJECT_SOURCE_DIR}/src/fork/foreign.c
    ${PROJECT_SOURCE_DIR}/src/fork/foreigncheck.c
    ${PROJECT_SOURCE_DIR}/src/fork/playbattle.c
    ${PROJECT_SOURCE_DIR}/src/fork/defence.c
    ${PROJECT_SOURCE_DIR}/src/fork/conquest.c
    ${PROJECT_SOURCE_DIR}/src/fork/conquest_state.c
    ${PROJECT_SOURCE_DIR}/src/fork/raid.c
    ${PROJECT_SOURCE_DIR}/src/fork/raid_state.c
    ${PROJECT_SOURCE_DIR}/src/fork/duel.c
    ${PROJECT_SOURCE_DIR}/src/fork/visit.c
    ${PROJECT_SOURCE_DIR}/src/fork/expedition.c
    ${PROJECT_SOURCE_DIR}/src/fork/expedition_state.c
    ${PROJECT_SOURCE_DIR}/src/fork/battlemind.c
    ${PROJECT_SOURCE_DIR}/src/fork/react.c
    ${PROJECT_SOURCE_DIR}/src/fork/react_choose.c
    ${PROJECT_SOURCE_DIR}/src/fork/opponent.c
    ${PROJECT_SOURCE_DIR}/src/fork/opponent_city.c
    ${PROJECT_SOURCE_DIR}/src/fork/opponent_trade.c
    ${PROJECT_SOURCE_DIR}/src/fork/spy.c
    ${PROJECT_SOURCE_DIR}/src/fork/features.c
    ${PROJECT_SOURCE_DIR}/src/fork/opponent_lock.c
    ${PROJECT_SOURCE_DIR}/src/fork/opponent_kept.c
    ${PROJECT_SOURCE_DIR}/src/fork/opponent_ledger.c
    ${PROJECT_SOURCE_DIR}/src/fork/opponent_mind.c
    ${PROJECT_SOURCE_DIR}/src/fork/opponent_state.c
    ${PROJECT_SOURCE_DIR}/src/fork/simulate.c
    ${PROJECT_SOURCE_DIR}/src/fork/holding_sim.c
    ${PROJECT_SOURCE_DIR}/src/fork/house_log.c
    ${PROJECT_SOURCE_DIR}/src/fork/city_log.c
    ${PROJECT_SOURCE_DIR}/src/fork/holding_play.c
    ${PROJECT_SOURCE_DIR}/src/fork/holding_vanilla.c
    ${PROJECT_SOURCE_DIR}/src/fork/holding_advisors.c
    ${PROJECT_SOURCE_DIR}/src/fork/screens.c
    ${PROJECT_SOURCE_DIR}/src/fork/controls.c
    ${PROJECT_SOURCE_DIR}/src/fork/plays.c
    ${PROJECT_SOURCE_DIR}/src/fork/agent.c
    ${PROJECT_SOURCE_DIR}/src/fork/agent_parse.c
    ${PROJECT_SOURCE_DIR}/src/fork/screens_parse.c
    ${PROJECT_SOURCE_DIR}/src/fork/duty.c
    ${PROJECT_SOURCE_DIR}/src/fork/duty_choose.c
    ${PROJECT_SOURCE_DIR}/src/fork/sim_exams.c
    ${PROJECT_SOURCE_DIR}/src/fork/holding_supply.c
    ${PROJECT_SOURCE_DIR}/src/fork/fork.c
    ${PROJECT_SOURCE_DIR}/src/fork/meta.c
    ${PROJECT_SOURCE_DIR}/src/fork/save_ext.c
    ${PROJECT_SOURCE_DIR}/src/fork/selftest.c
    ${PROJECT_SOURCE_DIR}/src/fork/spend_meter.c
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
        ${PROJECT_SOURCE_DIR}/test/fork/test_decisions.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_tools.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_screens.c
        ${PROJECT_SOURCE_DIR}/src/fork/screens_parse.c
        ${PROJECT_SOURCE_DIR}/src/fork/duty_choose.c
        ${PROJECT_SOURCE_DIR}/src/fork/agent_parse.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_agent.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_assets.c
        ${PROJECT_SOURCE_DIR}/src/fork/holding_supply.c
        ${PROJECT_SOURCE_DIR}/src/fork/playlog_line.c
        ${PROJECT_SOURCE_DIR}/src/fork/save_ext.c
        ${PROJECT_SOURCE_DIR}/src/fork/opponent_lock.c
        ${PROJECT_SOURCE_DIR}/src/fork/opponent_kept.c
        ${PROJECT_SOURCE_DIR}/src/fork/opponent_ledger.c
        ${PROJECT_SOURCE_DIR}/src/fork/conquest_state.c
        ${PROJECT_SOURCE_DIR}/src/fork/raid_state.c
        ${PROJECT_SOURCE_DIR}/src/fork/opponent_state.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_opponent.c
        ${PROJECT_SOURCE_DIR}/src/fork/features.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_features.c
        ${PROJECT_SOURCE_DIR}/src/fork/react_choose.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_react.c
        ${PROJECT_SOURCE_DIR}/src/fork/expedition_state.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_expedition.c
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
        ${PROJECT_SOURCE_DIR}/src/core/random.c
        ${PROJECT_SOURCE_DIR}/ext/cJSON/cJSON.c
    )
    target_include_directories(fork_tests PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/ext)
    target_link_libraries(fork_tests Threads::Threads)
    add_test(NAME fork_tests COMMAND fork_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  endif()
endmacro()
