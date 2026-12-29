#pragma once

/* ===========================================================================
   StreamForge v1.3.0 — closed-loop definition.

   Every number here is coupled. Change ONE and the chain below moves:
       CONSUMER_DELAY_MS -> d -> steady-state pace -> loop delay
       -> K_max -> K_P -> quantisation floor -> LSBs per buffer

   Re-derive the chain if you touch anything. Pure preprocessor header:
   no includes, no ESP headers — safe for host tests.
   =========================================================================== */

/* ---stress test macro ---*/
#define STRESS_TEST_BOUNDED 0 
#define VERBOSE_MASTER 0
/* ---- plant shape ---------------------------------------------------------- */
#define PKT_SIZE    256      /* bytes per frame   */
#define DATA_SIZE (PKT_SIZE - 2)   /* CRC covers all but the last 2   */
#define PKT_PACE_IDX   2       /* payload byte carrying the pace command */

#define POOL_SIZE  8       /* C — ceiling of N  */
#define PRIME_COUNT 2       /* buffers pre-armed into DMA — floor of N AND a dead time term cause B = PRIME_COUNT * T_txn, where T is the trasnaction time and t_xn
                               is time to go across the wire   */

/* ---- control loop -------------------------------------------------------- */
#define TS_MS               10      /* T_s — control period (100 Hz)             */
#define R        ((float)POOL_SIZE / 2.0f)   /* r = 4.0, interior  */

/* ---- actuator rails ------------------------------------------------------
   FAST: bounded by OS overhead. vTaskDelay(1) doesnt deliver 1 ms
   SLOW: must exceed the load, or N saturates at the ceiling.
   Both are gain-design decisions, not transport limits.                    */
#define PACE_FASTEST_MS     5
#define PACE_SLOWEST_MS     80
#define U_MAX               ((float)TS_MS / PACE_FASTEST_MS)   /* 2.0  /tick   */
#define U_MIN               ((float)TS_MS / PACE_SLOWEST_MS)   /* 0.125 /tick  */

/* ---- disturbance ---------------------------------------------------------
   The consumer's service time. THE throughput limiter.
   d = 1000 / CONSUMER_DELAY_MS = 28.6 pkt/s = 0.286 arrivals/tick.
   Chosen so the steady-state pace (35 ms) sits >= 2x above the quantisation
   Measured: 28.6 pkt/s (1941 packets / 67.9 s), 0 errors, heap flat over 60 s. */
#define CONSUMER_DELAY_MS   35
#define PACE_BOOT_MS        CONSUMER_DELAY_MS   /* master's boot default       */

/* ---- gains ---------------------------------------------------------------
   ceiling: d = 11 ticks (measured from the ring period P = 42 ticks at the
   boundary; corroborated by the echo lag and the delay accounting)
     K_max = 2 sin(pi/(2(2d-1))) = 0.1495
   K_P = 0.04 is 27% of the ceiling (3.7x margin).

   hardware sweep (v1.4.0; shipped value is 0.04):
     K_P 0.04    27%  holds, no ring (1.4% off-setpoint, boot transient only)
     K_P 0.10    67%  sustained +-1 limit cycle, P = 420 ms
     K_P 0.1256  84%  sustained +-1 limit cycle
     K_P 0.15   100%  +-1 limit cycle, pace clips at 80 ms (u < U_MIN)

   The practical boundary is BELOW the linear closed form: occupancy is an
   integer, so the loop has a +-0.5 buffer deadband the linear model ignores.
*/
#define K_P                 0.04f
#define KI_TS               0.0015f     /* Ki * Ts, precomputed               */

/* ---- compile-time contract ----------------------------------------------- */
#if (POOL_SIZE < 4)
#  error "POOL_SIZE must be >= 4 for an interior setpoint"
#endif
#if (PRIME_COUNT >= POOL_SIZE / 2)
#  error "PRIME_COUNT must be < POOL_SIZE/2, or the setpoint is unreachable"
#endif
#if (PACE_FASTEST_MS >= PACE_SLOWEST_MS)
#  error "actuator rails inverted"
#endif
#if (CONSUMER_DELAY_MS > PACE_SLOWEST_MS)
#  error "CONSUMER_DELAY_MS exceeds PACE_SLOWEST_MS — the load cannot be matched"
#endif