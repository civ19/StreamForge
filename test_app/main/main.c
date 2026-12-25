#include "unity.h"

extern void test_pid_matches_python_trace(void);
extern void test_pid_clamps_high(void);
extern void test_pid_clamps_low(void);
extern void test_pid_seed_no_kick(void);
extern void test_pid_integrates(void);

void app_main(void) {
    
    UNITY_BEGIN();
    RUN_TEST(test_pid_matches_python_trace);
    RUN_TEST(test_pid_clamps_high);
    RUN_TEST(test_pid_clamps_low);
    RUN_TEST(test_pid_seed_no_kick);
    RUN_TEST(test_pid_integrates);

    UNITY_END();
}