# StreamForge

**A closed-loop SPI data pipeline on ESP32-S3: DMA, double buffering, explicit buffer
ownership, and a PI controller regulating buffer occupancy in real time.**

StreamForge is not "how to transfer bytes over SPI". It is the answer to two questions:
how do you keep data moving continuously while two subsystems own the same memory at
different times, and **how do you keep that pipeline at a chosen operating point when
nothing about it is constant.**

---

## Headline results

68 s closed-loop run, 1941 packets, no errors.

| | |
|---|---|
| Setpoint held | **99.1 %** of samples (6730 / 6794) |
| Steady-state error | **0 buffers** |
| Settling time | **2.5 s** from boot |
| Overshoot | **25 %** (1 buffer) |
| Actuator saturation | **never** (u ∈ [0.238, 0.342] of [0.125, 2.0]) |
| Sequence errors | **0** |
| Malformed packets | **0** |
| Task timeouts | **0** |
| Heap drift over 60 s | **0 bytes** (356 156 → 356 156, 1714 packets) |
| Peak stack (PID task) | **2156 B** of 6144 B |

---

## The control problem

The pipeline has a buffer pool. If the producer outruns the consumer the pool fills to
its ceiling; if the consumer outruns the producer it drains to its floor. Neither is
useful. The goal is to hold a setpoint in the middle.

| | |
|---|---|
| **Measurement** | occupancy `N = POOL_SIZE − uxQueueMessagesWaiting(empty_queue)` |
| **Setpoint** | `r = 4` of 8 buffers |
| **Actuator** | the master's inter-transaction delay `pace_ms` |
| **Controller** | velocity-form PI, `T_s = 10 ms` |
| **Disturbance** | the consumer's service time (`vTaskDelay(35)`) |

### The plant is an integrator with dead time

```
N[k] = N[k-1] + a[k] − d[k]
```

Occupancy is the accumulated difference between arrivals and departures. That is the
discrete integrator equation, so the plant is type-1: **there is no restoring force.**
Leave the loop open and `N` runs to whichever rail the rates favour and stays there.
That is what makes the controller load-bearing rather than decorative — the loop does
not "settle" without one.

Because the actuator *is* a delay, the dead time is not a constant: it contains a pace
period, so it moves with the operating point. Measured open loop: **T_d ≈ 20–30 ms**;
the closed-loop loop delay at the operating point works out to **≈ 11 ticks
(110 ms)**.

### Why the velocity form, and why no D

$$\Delta u[k] = K_p\bigl(e[k]-e[k-1]\bigr) + K_iT_s\,e[k]$$

* **Velocity form.** Its only state is `u_prev`, and that is clamped. **Integral windup
  is structurally impossible** — there is no accumulator to run away while the actuator
  sits at a rail. It also gives bumpless start: seed `u_prev` with the current pace and
  the controller takes over with no jump.
* **No D term.** The measurement is an integer occupancy. Differentiating it amplifies
  quantisation noise — the "derivative" is either zero or a spike. A documented
  rejection, not an omission.
* **Gains verified on silicon, both of them.** `e = ±1 → Δu = ∓0.0415`
  (0.0400 from `K_p` + 0.0015 from `K_iT_s`); and during a held error the boot ramp
  steps `u` by exactly 0.0015 per tick.

### Parameter rationale

Every number is coupled. Change one and the chain moves:
`CONSUMER_DELAY_MS → d → steady-state pace → loop delay → K_max → K_P → quantisation floor`.

| Parameter | Value | Why |
|---|---|---|
| `POOL_SIZE` | 8 | ceiling of `N`; the pool is 8×2×16 B = 256 B of DMA heap |
| `PRIME_COUNT` | 2 | buffers pre-armed into DMA — **sets the floor of `N`** |
| `r` | 4 | interior to [2, 8] → authority in both directions |
| `TS_MS` | 10 | 100 Hz — 5–10 samples per dead time |
| `PACE_FASTEST_MS` | 5 | OS overhead floor (`vTaskDelay(1)` does not deliver 1 ms) |
| `PACE_SLOWEST_MS` | 80 | must exceed the load, or `N` saturates at the ceiling |
| `U_MAX` / `U_MIN` | 2.0 / 0.125 | arrivals per tick, `TS_MS / pace` |
| `CONSUMER_DELAY_MS` | 35 | the disturbance: `d` = 28.6 pkt/s |
| `K_P` | 0.04 | 27 % of the ceiling at the operating point (~3.7× margin) |
| `KI_TS` | 0.0015 | `K_i·T_s ≈ K_P/27` |
| `K_D` | 0 | rejected — see above |

**Stability ceiling** (proportional-only result, derived from the characteristic
polynomial): `K_max = 2 sin(π / (2(2d−1)))`.

| d (ticks) | K_max |
|---|---|
| 3 (sim) | 0.618 |
| **11 (operating point)** | **0.149** |
| 20 (slow rail) | 0.080 |

Validated in the Python model: at `T_d = 3` the measured boundary was ≈ 0.6 against a
predicted 0.618; at `T_d = 5` the loop was unstable at 0.5 against a predicted ceiling
of 0.347.

### The quantisation floor — the real performance limit

Two discrete effects bound performance, and neither is fixable by tuning:

* **The measurement is an integer buffer.** The smallest error the controller can see is
  ±0.5 buffer. Holding `N = 4` to within one buffer *is* the resolution of the sensor.
* **The actuator is a 1 ms byte.** At the operating pace of 34 ms, one LSB is **2.9 %**
  of the rate. A useful design floor follows: the pace must satisfy
  `pace ≥ √(T_s / K_p)` = 16 ms, or the controller's smallest correction is finer than
  the actuator can express. The operating point sits ≥ 2× above it (≈ 5 LSBs per buffer
  of error).

### The command channel

SPI is full duplex, and the slave's `tx_buf` was previously unused. It now carries the
control command back to the master:

| direction | carrier | meaning |
|---|---|---|
| slave → master | slave `tx_buf[2]` → master `rx_buf[2]` | the PID's commanded pace |
| master → slave | master `tx_data[2]` → slave `rx_buf[2]` | the master's *actual* pace (echo) |

The echo exists because the two boards have independent clocks: it lets the slave log
both signals against one timestamp. It is also the diagnostic that proves the actuator
is being honoured.

**Measured command-path latency: 130 ms (13 samples)** — an echo-lag fit over windows
around pace transitions. Consistent with the loop-delay decomposition (110 ms) plus one
in-flight transaction. A pace byte of 0 means "no command yet" and is used only during
boot.

---

## Architecture

Two FreeRTOS queues carry **ownership tokens**, not notifications. A buffer is in
exactly one of four places: `empty_queue`, armed in DMA, `full_queue`, or held by the
consumer.

```
        ┌────────────┐   arm    ┌──────────┐  complete  ┌──────────┐
        │ empty_queue├─────────►│ SPI/DMA  ├───────────►│full_queue│
        └────────────┘          └──────────┘            └────┬─────┘
              ▲                                               │
              │           ┌──────────┐                        ▼
              └───────────┤ consumer │◄───────────────────────┘
                          └──────────┘
              N = POOL_SIZE − uxQueueMessagesWaiting(empty_queue)
```

**Priming.** A slave cannot clock itself, so buffers must be armed in the driver before
the master speaks. The primed count is therefore the **floor** of occupancy, and the
pool size is the **ceiling**. Priming the whole pool (all 8) leaves `empty_queue` empty
forever and the plant goes dead — occupancy pins at 8 and no pace can move it. Priming
2 of 8 leaves the setpoint interior and both directions of authority.

**Pool of 8, not 2.** With 2 buffers occupancy takes three values and the controller
degenerates into a bang-bang relay. 8 gives 9 levels and headroom on both sides.

---

## Measured results

Full method and per-metric provenance in [`sim/benchmark.py`](sim/benchmark.py); raw
capture in [`docs/trace_closed_loop.txt`](docs/trace_closed_loop.txt).

![closed loop](docs/hw_trace_closed_loop.png)

*Top: occupancy `N`. Middle: commanded pace vs. the pace echoed back by the master.
Bottom: controller output `u`, with the steady-state load `d` marked. Boot transient
settles in 2.5 s; the excursion at t ≈ 29 s is a disturbance the loop rejects.*

| Metric | Value | How measured |
|---|---|---|
| Duration / packets | 67.9 s / 1941 | capture |
| Throughput | 28.6 pkt/s (458 B/s @ 16 B) | `Δpackets / Δt` |
| Occupancy distribution | 3: 44 · **4: 6730** · 5: 20 | 99.1 % at setpoint |
| Steady-state error | 0 buffers | mean `N` over the last 20 s |
| Settling time | 2.5 s | last sample ≠ r within the boot window |
| Overshoot | 25 % (1 buffer) | peak `N` in the transient |
| Disturbances after boot | 4, each 1 buffer, each 1 sample | bursts of `N ≠ r` |
| Disturbance recovery | 4 single-sample excursions after boot, all exactly 1 buffer — consistent with the ±0.5 buffer measurement floor. The loop returned to r within one control period. |
| Saturation | 0 samples | `u` ∈ [0.238, 0.342]; `pace` ∈ [29, 42] |
| Command-path latency | 130 ms | echo-lag fit, peak plateau 11–14 samples |
| Heap over 60 s | 356 156 → 356 156, **0 B drift** | `#heap` every 10 s, 1714 packets |
| Peak stack | 2156 B of 6144 (3.9 KB free) | `6144 − uxTaskGetStackHighWaterMark` |
| Reliability | rec 1714 / valid 1713, seq 0, magic 0, crc 0, timeout 0 | `#stats` |

`rec − valid = 1` is not a dropped packet: `rec` increments on dequeue and `valid`
~35 ms later after processing, so a snapshot taken in between shows the packet in
flight.

### SITL Python model 

The controller was developed against a simulation of the plant
([`sim/plant.py`](sim/plant.py)) with the same structure as the firmware, and both
PID forms ([`sim/pid.py`](sim/pid.py)). It produced the offset formula
(`N_ss = r − d/K_p`), the stability boundary and the windup comparison before any of it
ran on hardware.

| Simulated (`T_d` = 2 ticks) | |
|---|---|
| Offset at `K_p` = 0.3 / 0.4 / 0.5 | 0.667 / 1.503 / 1.897 — formula predicts 0.667 / 1.500 / 2.000 |
| Windup, no clamp vs conditional integration | 49 ticks pinned at ceiling vs 5 |
| Oscillation period at the boundary | 10.5–11 ticks measured, 10.7 predicted, 12 from the continuous formula |

![windup](docs/internals.png)

### Integral windup vs no windup test on sim

![windup_comp](docs/simulations/windup_test.png)
---

## Validation

Unity tests on target ([`test_app`](test_app/)), 8 tests:

| Test | What it proves |
|---|---|
| `test_pid_matches_python_trace` | the C module replays a Python-generated `(N, u)` golden vector |
| `test_pid_clamps_high` / `_low` | output clamps are correct at both rails |
| `test_pid_seed_no_kick` | seeding suppresses the first-tick proportional kick |
| `test_pid_integrates` | constant error raises `u` by `Ki_ts·e` per tick |
| `test_wrong_magic_byte_gets_dropped` | bad magic → `PKT_MALF_MAGIC`, buffers cleared |
| `test_wrong_seq_gets_dropped` | sequence break → `PKT_SEQ_BREAK`, resync, buffers cleared |
| `test_pipeline_MalformedPacket_...` | an integration test of queue ownership and buffer recycling |

`pid.c` has **zero ESP dependencies** — no `esp_log`, no FreeRTOS, no `esp_timer` — so
the arithmetic is host-testable and the module ports unchanged to another MCU.

---

## Findings worth keeping

* **The floor is quantisation, not the gains.** `N` is an integer, so ±0.5 buffer is the
  sensor resolution; no tuning improves on it.
* **The dead time is state-dependent** because the actuator is a delay — the class of
  problem textbook loops don't have.
* **Priming sets the occupancy floor.** Priming all 8 buffers removed the plant's
  dynamics entirely.
* **A hidden liveness dependency.** The consumer task was bounded at 30 s by an earlier
  stress-test timer. When it exited, buffers stopped returning, `N` pinned at 8 and the
  pipeline deadlocked — the controller was still running and correct, but the plant had
  stopped. The signature (`pace_seen` frozen, `delta_d` = 0) is now documented.
* **Instability is not the only failure mode.** The two others were actuator saturation
  and the loop simply not being driven. A flat trace proves nothing about whether the
  controller still *does* anything — the disturbance at t ≈ 29 s does.

### Crash attribution — honest note

An earlier build crashed at ~49 s. It stopped after the PID task stack went from 4096 to
6144 B, but the measured high-water mark is 2156 B, meaning the 4096 B allocation had
~1.9 KB spare. **So the stack was not the root cause.** CPU frequency (160 → 240 MHz)
and the console baud rate changed in the same build; the crash has not recurred across
several 60 s+ runs. Root cause: not definitively identified.

---

## Build and run

```powershell
. .\env.ps1                  # IDF_PATH, toolchain, clears ambient IDF_TARGET

make build                   # all three projects
make flash-master            # ESP32,    COM7
make flash-slave             # ESP32-S3, COM5

make capture-slave           # raw serial capture → trace.txt  (Ctrl+C to stop)

python sim\benchmark.py docs\trace_closed_loop.txt   # → benchmarks.csv + markdown
python sim\plot_hw_trace.py docs\trace_closed_loop.txt
```

Note: `idf.py monitor` buffers stdout when redirected, which silently discards the
panic text on Ctrl+C. `capture-slave` uses raw pyserial for that reason.

---

## Roadmap

* **v1.0.0** — SPI/DMA pipeline, double buffering, FreeRTOS queues, ownership, stress testing ✅
* **v1.1.0** — CRC16 validation, sequence tracking ✅
* **v1.2.0** — Unity + FFF test infrastructure ✅
* **v1.3.0** — closed-loop buffer occupancy control ✅
  * occupancy measurement, velocity-form PI, pace command channel
  * dead-time characterisation, stability ceiling, quantisation analysis
  * stability, response-time and underrun/overrun benchmarking
* **v1.4.0** — higher throughput
  * `PKT_SIZE` 16 → 256 B, SCLK 1 → 8 MHz
  * theoretical vs. empirical `K_max(d)` and `P(d)` curves
  * re-measure the dead time at the new operating point

---

## Technology

| Area | Technology |
|---|---|
| MCUs | ESP32 (master) · ESP32-S3 (slave) |
| Language | C |
| Framework | ESP-IDF 5.5 |
| RTOS | FreeRTOS |
| Communication | SPI (DMA, full duplex) |
| Synchronisation | FreeRTOS queues, semaphore |
| Memory | DMA-capable heap, static pools |
| Control | discrete PI, velocity form, `T_s` = 10 ms |
| Testing | Unity, FFF, Python reference model |