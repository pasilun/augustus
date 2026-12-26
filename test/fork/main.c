#include "test.h"

int test_failures;
int test_checks;

int main(void)
{
    test_save_ext();
    test_expedition();
    test_opponent();
    test_features();
    test_react();
    test_ai();
    test_m1();
    test_decisions();
    test_tools();
    test_screens();
    test_agent();
    test_assets();
    printf("%d checks, %d failures\n", test_checks, test_failures);
    return test_failures ? 1 : 0;
}
