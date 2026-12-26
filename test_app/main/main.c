#include "unity.h"

//pipeline tests
extern void test_dma_alloc_returns_null_cleanly(void);
extern void test_wrong_magic_byte_gets_dropped(void);
extern void test_wrong_seq_gets_dropped(void);
extern void test_pipeline_MalformedPacket_ShouldBypassDownstreamAndSafelyRecycle(void); //integration test

extern void test_pid_matches_python_trace(void);
extern void test_pid_clamps_high(void);
extern void test_pid_clamps_low(void);
extern void test_pid_seed_no_kick(void);
extern void test_pid_integrates(void);

void app_main(void) {
    
    UNITY_BEGIN();

    RUN_TEST(test_dma_alloc_returns_null_cleanly);
    RUN_TEST(test_wrong_magic_byte_gets_dropped);
    RUN_TEST(test_wrong_seq_gets_dropped);
    RUN_TEST(test_pipeline_MalformedPacket_ShouldBypassDownstreamAndSafelyRecycle);
    
    RUN_TEST(test_pid_matches_python_trace);
    RUN_TEST(test_pid_clamps_high);
    RUN_TEST(test_pid_clamps_low);
    RUN_TEST(test_pid_seed_no_kick);
    RUN_TEST(test_pid_integrates);

    UNITY_END();
}