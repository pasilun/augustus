# Empire fork: all fork sources and tests are declared here, so CMakeLists.txt only needs
# one include() and one ${FORK_FILES} line. Keeps upstream merges small.

set(FORK_FILES
    ${PROJECT_SOURCE_DIR}/src/fork/chronicle.c
    ${PROJECT_SOURCE_DIR}/src/fork/fork.c
    ${PROJECT_SOURCE_DIR}/src/fork/meta.c
    ${PROJECT_SOURCE_DIR}/src/fork/save_ext.c
    ${PROJECT_SOURCE_DIR}/src/fork/selftest.c
    ${PROJECT_SOURCE_DIR}/src/fork/text.c
    ${PROJECT_SOURCE_DIR}/src/ai/budget.c
    ${PROJECT_SOURCE_DIR}/src/ai/http_curl.c
    ${PROJECT_SOURCE_DIR}/src/ai/log.c
    ${PROJECT_SOURCE_DIR}/src/ai/provider_llm.c
    ${PROJECT_SOURCE_DIR}/src/ai/provider_mock.c
    ${PROJECT_SOURCE_DIR}/src/ai/provider_replay.c
    ${PROJECT_SOURCE_DIR}/src/ai/request.c
    ${PROJECT_SOURCE_DIR}/src/ai/roles.c
    ${PROJECT_SOURCE_DIR}/src/ai/worker.c
    ${PROJECT_SOURCE_DIR}/ext/cJSON/cJSON.c
)

# libcurl for the network AI providers (macOS and Linux only, see FORK.md)
find_package(CURL REQUIRED)
find_package(Threads REQUIRED)

option(FORK_BUILD_TESTS "Build the empire fork's unit tests (no game assets needed)" OFF)

# Called once at the end of CMakeLists.txt, after the game target exists: links the fork's
# libraries into the game and adds the tests.
# A macro, not a function: enable_testing() must run in the top-level scope
macro(fork_setup_targets)
  target_link_libraries(${SHORT_NAME} CURL::libcurl Threads::Threads)
  if(FORK_BUILD_TESTS)
    enable_testing()
    add_executable(fork_tests
        ${PROJECT_SOURCE_DIR}/test/fork/main.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_save_ext.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_ai.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_m1.c
        ${PROJECT_SOURCE_DIR}/src/fork/chronicle.c
        ${PROJECT_SOURCE_DIR}/src/fork/save_ext.c
        ${PROJECT_SOURCE_DIR}/src/fork/text.c
        ${PROJECT_SOURCE_DIR}/src/ai/budget.c
        ${PROJECT_SOURCE_DIR}/src/ai/log.c
        ${PROJECT_SOURCE_DIR}/src/ai/provider_llm.c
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
