# Empire fork: all fork sources and tests are declared here, so CMakeLists.txt only needs
# one include() and one ${FORK_FILES} line. Keeps upstream merges small.

set(FORK_FILES
    ${PROJECT_SOURCE_DIR}/src/fork/fork.c
    ${PROJECT_SOURCE_DIR}/src/fork/meta.c
    ${PROJECT_SOURCE_DIR}/src/fork/save_ext.c
    ${PROJECT_SOURCE_DIR}/src/fork/selftest.c
    ${PROJECT_SOURCE_DIR}/src/ai/log.c
    ${PROJECT_SOURCE_DIR}/src/ai/provider_mock.c
    ${PROJECT_SOURCE_DIR}/src/ai/provider_replay.c
    ${PROJECT_SOURCE_DIR}/src/ai/request.c
    ${PROJECT_SOURCE_DIR}/ext/cJSON/cJSON.c
)

option(FORK_BUILD_TESTS "Build the empire fork's unit tests (no game assets needed)" OFF)

# A macro, not a function: enable_testing() must run in the top-level scope
macro(fork_add_tests)
  if(FORK_BUILD_TESTS)
    enable_testing()
    add_executable(fork_tests
        ${PROJECT_SOURCE_DIR}/test/fork/main.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_save_ext.c
        ${PROJECT_SOURCE_DIR}/test/fork/test_ai.c
        ${PROJECT_SOURCE_DIR}/src/fork/save_ext.c
        ${PROJECT_SOURCE_DIR}/src/ai/log.c
        ${PROJECT_SOURCE_DIR}/src/ai/provider_mock.c
        ${PROJECT_SOURCE_DIR}/src/ai/provider_replay.c
        ${PROJECT_SOURCE_DIR}/src/ai/request.c
        ${PROJECT_SOURCE_DIR}/src/core/buffer.c
        ${PROJECT_SOURCE_DIR}/ext/cJSON/cJSON.c
    )
    target_include_directories(fork_tests PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/ext)
    add_test(NAME fork_tests COMMAND fork_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  endif()
endmacro()
