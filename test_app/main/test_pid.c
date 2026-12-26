#include "unity.h"
#include "pid.h"
#include "trace_pid.h"
#include <stddef.h>

/*regression: C must match the Python sim */
void test_pid_matches_python_trace(void)
{
    pid_ctrl_t p;
    pid_init(&p, TRACE_KP, TRACE_KI_TS, 0.0f, TRACE_U_PREV, TRACE_U_MAX, TRACE_R);

    for (size_t i = 0; i < TRACE_LEN; i++) {
        float u = pid_update(&p, trace_n[i]);
        char msg[80];
        snprintf(msg, sizeof msg, "tick %zu exp=%.4f got=%.4f", i, (double)trace_u[i], (double)u);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.001f, trace_u[i], u, msg);
    }
}

/*upper clamp */
void test_pid_clamps_high(void)
{
    pid_ctrl_t p;
    pid_init(&p, /*K_p=*/1.0f, /*Ki_ts=*/0.0f, /*e_prev=*/0.0f,
             /*u_prev=*/0.0f, /*u_max=*/4.0f, /*r=*/4.0f);
    /* e= 4, kp = 1 -> wants u = 4. Push harder: N = -100 -> e = 104. */
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.0f, pid_update(&p, -100.0f));
}

/*lower clamp */
void test_pid_clamps_low(void)
{
    pid_ctrl_t p;
    pid_init(&p, 1.0f, 0.0f, 0.0f, 2.0f, 4.0f, 4.0f);
    /* N = 100 -> e = -96 -> wants a huge negative u; must floor at 0 */
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, pid_update(&p, 100.0f));
}

/*seeding: no proportional kick on the first tick */
void test_pid_seed_no_kick(void)
{
    pid_ctrl_t p;
    pid_init(&p, 1.0f, 0.0f, 0.0f, /*u_prev=*/2.0f, 4.0f, 4.0f);
    seed_pid(&p, /*e_prev=*/4.0f);   /* = r - N, so the difference is zero */

    /*e = 4 - 0 = 4. kp*(4 - 4) = 0, ki = 0 -> output must not move. */
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.0f, pid_update(&p, 0.0f));
}

/* the accumulator: constant error must raise u by ki_ts*e each tick */
void test_pid_integrates(void)
{
    pid_ctrl_t p;
    pid_init(&p, /*K_p=*/0.0f, /*Ki_ts=*/0.1f, /*e_prev=*/4.0f,
             /*u_prev=*/0.0f, /*u_max=*/10.0f, /*r=*/4.0f);

    /* e = 4 every tick, ki_ts = 0.1 -> +0.4 per tick */
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.4f, pid_update(&p, 0.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.8f, pid_update(&p, 0.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.2f, pid_update(&p, 0.0f));
}