#include "test.h"

int test_failures;
int test_checks;

int main(void)
{
    test_save_ext();
    test_ai();
    test_m1();
    test_voice();
    test_decisions();
    test_tools();
    test_holding_v3();
    test_screens();
    test_agent();
    printf("%d checks, %d failures\n", test_checks, test_failures);
    return test_failures ? 1 : 0;
}
