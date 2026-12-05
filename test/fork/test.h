#ifndef TEST_FORK_TEST_H
#define TEST_FORK_TEST_H

#include <stdio.h>

extern int test_failures;
extern int test_checks;

#define CHECK(cond) do { \
    test_checks++; \
    if (!(cond)) { \
        test_failures++; \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

void test_save_ext(void);
void test_ai(void);
void test_m1(void);
void test_voice(void);
void test_decisions(void);
void test_citizens(void);
void test_finder(void);
void test_tools(void);
void test_town(void);
void test_holding_v3(void);

#endif // TEST_FORK_TEST_H
