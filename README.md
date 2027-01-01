# StreamForge

**A closed-loop SPI data pipeline on two ESP32s.** DMA, double buffering, explicit buffer
ownership across FreeRTOS queues, and a PI controller that holds the pipeline at a
chosen occupancy — **FreeRTOS, no Arduino layer, no HAL.**

StreamForge is not "how to move bytes over SPI". It answers two questions: how do you
keep data moving continuously while two subsystems own the same memory at different
times, and **how do you keep that pipeline at an operating point when the plant is an
integrator, the actuator is a delay, and the sensor reports whole buffers.**

---

## Headline results

Two 66–68 s closed-loop captures, one per hardware revision, ~1900 packets each, no
errors of any kind.

| | v1.3.0 — 16 B / 1 MHz | v1.4.0 — 256 B / 8 MHz |
|---|---|---|
| Setpoint held (`N = 4`) | **99.1 %** of samples | **98.6 %** |
| Steady-state error | **0 buffers** | **0 buffers** |
| Settling from boot | 2.5 s | 3.3 s |
| Overshoot | 25 % (1 buffer) | 25 % (1 buffer) |
| Actuator saturation | **never** | **never** |
| Sequence errors / malformed / timeouts | **0 / 0 / 0** | **0 / 0 / 0** |
| Heap drift | **0 B** over 60 s (1714 packets) | **0 B** over 60 s |
| Peak stack (PID task) | 2156 B of 6144 | 2156 B of 6144 |
| Throughput | 458 B/s | **7314 B/s** (16×) |
| Rate | 28.6 pkt/s | 28.6 pkt/s — unchanged |

**16× the payload and 8× the bus clock, with no change in control behaviour.**

---

## The system

Two microcontrollers, four cores, three tasks on the slave and one on the master.

```mermaid
flowchart TB
  subgraph M["ESP32 master · COM7 · target esp32"]
    MC1["core 1<br/><b>master_transmit_task</b><br/>priority 5<br/>producer + actuator"]
    MC0["core 0<br/>app_main / idle"]
  end
  subgraph S["ESP32-S3 slave · COM5 · target esp32s3"]
    SC1["core 1<br/><b>slave_transmit_task</b><br/>priority 5<br/>DMA pump, buffer ownership"]
    SC0A["core 0<br/><b>consumer_task</b><br/>priority 5<br/>validate + recycle"]
    SC0B["core 0<br/><b>pid_control_task</b><br/>priority 4<br/>T_s = 10 ms"]
  end
  MC1 -- "MOSI · payload + pace echo" --> SC1
  SC1 -- "MISO · pace command" --> MC1
```

- **The master is the producer and the actuator.** One transaction per
  `vTaskDelay(pace_ms)`; the pace byte it commands is the control input.
- **`slave_transmit_task` is not a producer** — it is a DMA pump. It keeps buffers
  armed in the driver, and it stamps the outgoing command into `tx_buf` at the moment
  it arms.
- **`consumer_task` is the disturbance.** Its `vTaskDelay(CONSUMER_DELAY_MS)` sets the
  service rate, and the loop regulates the *producer* against it.
- **`pid_control_task`** runs on a fixed 10 ms period via `vTaskDelayUntil`, reads the
  occupancy, and writes the pace command.

### Buffer ownership

Two FreeRTOS queues carry **ownership tokens**, not notifications. A buffer is in
exactly one of four places, and no subsystem touches one it does not own.

```mermaid
flowchart LR
  EQ["empty_queue<br/>depth POOL_SIZE"] -- "arm" --> DMA["SPI/DMA<br/>PRIME_COUNT armed"]
  DMA -- "complete" --> FQ["full_queue<br/>depth POOL_SIZE"]
  FQ -- "receive" --> CPU["consumer<br/>35 ms service time"]
  CPU -- "return" --> EQ
```

Occupancy is derived from the queue, never stored:

```c
N = POOL_SIZE − uxQueueMessagesWaiting(empty_queue)
```

**Priming.** A slave cannot clock itself, so buffers must be armed before the master
speaks. The primed count is therefore the **floor** of occupancy and the pool size is
the **ceiling** — and priming the whole pool (all 8) leaves `empty_queue` empty
forever, so the plant goes dead: `N` pins at 8 and no pace can move it. Priming 2 of
8 keeps the setpoint interior with authority in both directions.

**Pool of 8, not 2.** With 2 buffers occupancy takes three values and the controller
degenerates into a bang-bang relay. 8 gives 9 levels plus headroom on both sides.

---

## Concurrency: three asynchronous clocks

The thing that makes the traces hard to read is that three independent cadences are
superimposed. Every "weird" observation in the data is one of them.

| clock | period | drives |
|---|---|---|
| **control** | `T_s = 10 ms` (100 Hz) | read `N` → `pid_update` → write `pace_cmd` |
| **transport** | `pace_ms ≈ 34 ms` | master's `vTaskDelay`; one transaction per period; one arm + one stamp |
| **service** | `CONSUMER_DELAY_MS = 35 ms` | consumer's hold time; sets `d`, hence the steady-state pace |

They are incommensurate, and that is where the timing behaviour comes from:

- **`pace_cmd` is written every 10 ms but only *stamped* once per transaction.** The
  write waits 0 to one transaction period before the slave arms a buffer carrying it —
  a mean of half a transaction, uniform. This is the only genuinely random term in the
  loop delay and it is why `settling_s` varies run to run (2.5–4.3 s).
- **`d_k` reads 0, 0, 0, 1.** The consumer completes 28.6 packets per second while the
  control task samples at 100 Hz, so the integer count per sample is 0.286 — it
  alternates `0,0,0,1,0,0,0,1…`. That is aliasing of a slow flow sampled fast, not
  packet loss; the average is exact (`286 packets per 10 s`). It is why throughput is
  computed from the sum over a window, not from any single sample.
- **`pace_seen` lags `pace_cmd` by 13 samples.** The echo goes through the wire and
  back, so it is stale by design. It is a diagnostic, not an error signal.
- **A 10 s diagnostic burst costs ~11 ms of jitter.** Three `printf`s (~49 chars) at
  115200 baud block the control task for ~4.3 ms inside a 10 ms period. `vTaskDelayUntil`
  catches up, so a lost tick would show as an 11 ms timestamp step — indistinguishable
  from jitter. The integrity check is therefore to **count rows between `#stats`
  markers**: `stat_windows = [998, 1000, 1000, 1000, 1000, 1000]`. Every window after
  boot is exactly 1000; the 998 is the two boot iterations skipped while `pace_seen == 0`.

---

## The control problem

| | |
|---|---|
| **Measurement** | `N = POOL_SIZE − uxQueueMessagesWaiting(empty_queue)` |
| **Setpoint** | `r = POOL_SIZE / 2 = 4` of 8 buffers |
| **Actuator** | the master's inter-transaction delay `pace_ms`, via a 1-byte command |
| **Controller** | velocity-form PI, `T_s = 10 ms` |
| **Disturbance** | the consumer's service time, `vTaskDelay(35)` → `d = 28.6 pkt/s` |

```mermaid
flowchart LR
  N["N<br/>occupancy"] -- "e = r − N" --> C["pid_update()<br/>velocity form"]
  C -- "u  arrivals/tick" --> A["u_to_pace_ms()<br/>clamp 5..80 ms"]
  A -- "tx_buf[2]" --> M["master<br/>vTaskDelay(pace_ms)"]
  M -- "arrivals a" --> P["pipeline<br/>queues + DMA"]
  P --> N
```

### The plant is an integrator with dead time

$$N[k] = N[k-1] + a[k] - d[k]$$


Occupancy is the accumulated difference between arrivals and departures — the discrete
integrator equation. So the plant is type-1: **there is no restoring force.** Leave the
loop open and `N` runs to whichever rail the rates favour and stays there. That is what
makes the controller load-bearing rather than decorative: the loop does not "settle"
without one, and the only open-loop equilibrium is the knife-edge `a = d` exactly.

Because the actuator *is* a delay, the dead time is **not a constant** — it contains a
transaction period and therefore moves with the operating point. Measured open loop:
`T_d ≈ 20–30 ms`. Closed loop at the operating point: **d = 11 ticks**.

### Why the velocity form, and why no D

$$\Delta u[k] = K_p\bigl(e[k]-e[k-1]\bigr) + K_iT_s\,e[k]$$

- **Velocity form.** Its only state is `u_prev`, and that is clamped. **Integral windup
  is structurally impossible** — there is no accumulator to run away while the actuator
  sits at a rail. It also gives bumpless start: seed `u_prev` with the current pace and
  the controller takes over with no jump.
- **No D term.** The measurement is an integer occupancy; differentiating it amplifies
  quantisation noise, so the "derivative" is either zero or a spike. A documented
  rejection, not an omission.
- **Both gains verified on silicon.** `e = ±1 → Δu = ∓0.0415` (0.0400 from `K_p`, 0.0015
  from `K_iT_s`); and during a held error the boot ramp steps `u` by exactly 0.0015 per
  tick.

### Parameter rationale

Every number is coupled. Change one and the chain moves:
`CONSUMER_DELAY_MS → d → steady-state pace → loop delay → K_max → K_P → quantisation floor`.

| Parameter | Value | Why |
|---|---|---|
| `POOL_SIZE` | 8 | ceiling of `N`; the pool is 8 × 2 × 256 B = 4 KB of DMA heap (measured delta 3840 B) |
| `PRIME_COUNT` | 2 | buffers pre-armed into DMA — **sets the floor of `N`, and adds `PRIME_COUNT × T_txn` to the loop delay** |
| `r` | 4 | interior to [2, 8] → authority in both directions |
| `TS_MS` | 10 | 100 Hz → 42 samples per ring period; the ring period is 420 ms so there is nothing to gain from faster, and the printf budget is 2.2 KB/s |
| `PACE_FASTEST_MS` | 5 | OS overhead floor — `vTaskDelay(1)` does not deliver 1 ms |
| `PACE_SLOWEST_MS` | 80 | must exceed the load, or `N` saturates at the ceiling |
| `U_MAX` / `U_MIN` | 2.0 / 0.125 | arrivals per tick, `TS_MS / pace` |
| `CONSUMER_DELAY_MS` | 35 | the disturbance: `d = 28.6 pkt/s = 0.286` arrivals/tick |
| `K_P` | 0.04 | **27 % of the ceiling** at `d = 11` → 3.7× gain margin |
| `KI_TS` | 0.0015 | `K_i·T_s ≈ K_P/27` |
| `K_D` | 0 | rejected — see above |

A **compile-time contract** in `pid_defs.h` rejects combinations that cannot work:
`POOL_SIZE < 4`, `PRIME_COUNT >= POOL_SIZE/2` (setpoint unreachable),
inverted rails, `CONSUMER_DELAY_MS > PACE_SLOWEST_MS` (load cannot be matched).

### The quantisation floor — the real performance limit

Two discrete effects bound performance and neither is fixable by tuning:

- **The measurement is an integer buffer.** The smallest error the controller can see is
  ±0.5 buffer. Holding `N = 4` to within one buffer *is* the resolution of the sensor.
- **The actuator is a 1 ms byte.** At the operating pace of 34 ms one LSB is **2.9 %** of
  the rate, and near the fast rail it is far worse. A useful design floor follows:
  `pace ≥ √(T_s / K_p)` = 16 ms, or the smallest correction the controller can compute
  is finer than the actuator can express. The operating point sits ≥ 2× above it
  (≈ 5 LSBs per buffer of error).

### The command channel

SPI is full duplex and the slave's `tx_buf` was previously unused. It now carries the
control command back to the master, and the master echoes its own applied pace in the
other direction.

| direction | carrier | meaning |
|---|---|---|
| slave → master | slave `tx_buf[2]` → master `rx_buf[2]` | the PID's commanded pace |
| master → slave | master `tx_data[2]` → slave `rx_buf[2]` | the master's *actual* pace (echo) |

The echo exists because the two boards have independent clocks: it lets the slave log
both signals against one timestamp, and it is the diagnostic that proves the actuator
is being honoured. A pace byte of 0 means "no command yet" and occurs only during boot,
which is what makes the start bumpless.

**Measured command-path latency: 130 ms (13 samples)** — an echo-lag fit over windows
around pace transitions (the fit is flat elsewhere because `cmd` is constant; restricting
to transition windows gives a clear peak with a plateau over 11–14 samples, which is the
signature of the uniform write→stamp delay).

---

## Measured results

Method and per-metric provenance in [`sim/benchmark.py`](sim/benchmark.py); raw captures in
[`docs/`](docs/).

### v1.3.0 — 16 B packets, 1 MHz SCLK

![closed loop](docs/hw_trace_v14.png)

*Top: occupancy `N`. Middle: commanded pace vs. the pace echoed back by the master.
Bottom: controller output `u` with the steady-state load `d` marked. Boot transient,
then flat; the two excursions are disturbances the loop rejects.*

| Metric | Value | How measured |
|---|---|---|
| Duration / packets | 67.9 s / 1941 | capture |
| Throughput | 28.6 pkt/s (458 B/s @ 16 B) | Σ`delta_d` / Δt |
| Occupancy distribution | 3: 44 · **4: 6730** · 5: 20 | 99.1 % at setpoint |
| Steady-state error | 0 buffers | mean `N` over the last 20 s |
| Settling time | 2.5 s | last sample ≠ r inside the boot window |
| Overshoot | 25 % (1 buffer) | peak `N` in the transient |
| Disturbances after boot | 4, each 1 buffer, each 1 sample | bursts of `N ≠ r` |
| Saturation | 0 samples | `u ∈ [0.238, 0.342]`; `pace ∈ [29, 42]` |
| Command-path latency | 130 ms | echo-lag fit |
| Heap over 60 s | 356 156 → 356 156, **0 B drift** | `#heap` every 10 s, 1714 packets |
| Peak stack | 2156 B of 6144 | `6144 − uxTaskGetStackHighWaterMark` |
| Reliability | rec 1714 / valid 1713, seq 0, magic 0, crc 0, timeout 0 | `#stats` |

`rec − valid = 1` is not a dropped packet: `rec` increments on dequeue and `valid` ~35 ms
later after processing, so a snapshot taken in between shows the packet in flight.

### v1.4.0 — 256 B packets, 8 MHz SCLK

#### SCLK 1 → 8 MHz

A transaction takes $t_{\text{txn}} = \frac{\text{PKT}_{\text{SIZE}} \times 8}{\text{SCLK}}$. At $1\text{ MHz}$ with $256$-byte packets that is
**$2.05\text{ ms}$** — $41\%$ of the fastest pace the actuator can command ($5\text{ ms}$), so the pace the
controller writes is not the pace the plant receives. Requiring $t_{\text{txn}} \leq 5\%$ of the
$5\text{ ms}$ floor gives

$$\frac{2048\text{ bits}}{250\ \mu\text{s}} = 8.19\text{ MHz} \implies \text{SCLK} = 8\text{ MHz} \quad (256\ \mu\text{s},\ 5.1\%)$$

$8\text{ MHz}$ is the lowest standard value that satisfies it, comes from an integer divider
($80\text{ MHz APB} / 10$), and sits with $2\times$ margin under jumper-wire signal integrity —
verified: **0 CRC / 0 magic / 0 sequence errors at 8 MHz with 256 B**. The slave needs
no change; it takes the master's clock.


#### PKT_SIZE 16 → 256 B

`DATA_SIZE = PKT_SIZE − 2`, and `packet_size = PKT_SIZE` — it had been a hardcoded 16
which would have written the CRC **238 bytes past a 16-byte stack array**. The DMA
buffer pool grows by exactly `8 × 2 × 240 = 3840 B`, measured 356 156 → 352 316.

| | 16 B / 1 MHz | 256 B / 8 MHz |
|---|---|---|
| throughput | 458 B/s | **7314 B/s** (16×) |
| rate | 28.6 pkt/s | 28.6 pkt/s — set by the consumer, not the bus |
| steady-state error | 0 | 0 |
| saturation samples | 0 | 0 |
| echo lag | 13 samples | 13 samples |
| settling | 2.5 s | 3.3 s |

**No control regression**: occupancy, output and pace are indistinguishable between the
two builds. The throughput win comes from `PKT_SIZE`; the rate is the consumer's.

### Closed form vs. the discrete-time model

![theory](docs/kmax_theory_vs_empirical.png)

$K_{\max} = 2\sin\left(\frac{\pi}{2(2d-1)}\right)$, the proportional-only stability ceiling from the
characteristic polynomial $z^d - z^{d-1} + K = 0$. The red point is a boundary measured
in the Python model at $T_d = 3$ ($0.60$ against a predicted $0.618$); the green square is
the shipped hardware operating point. Right: the ring period at the boundary,
$P = 4d - 2$. **Inverting the closed form on the measured $K = 0.60$ recovers
$d = 3.08$**, matching the simulated $d = 3$ — the algebra and the discrete model agree.

Validated in the model: at $T_d = 3$ the boundary measured $\approx 0.60$; at $T_d = 5$ the loop
was unstable at $0.5$ against a predicted ceiling of $0.347$.


### Stability boundary measured on hardware

`K_p` swept across the predicted ceiling. The shipped value is 0.04.

![boundary sweep](docs/kmax_boundary_sweep.png)

| `K_p` | % of `K_max` | behaviour |
|---|---|---|
| 0.04 | 27 % | **holds** — 1.4 % of samples off-setpoint, boot transient only; autocorrelation peak at 70 ms is the transaction dither, not a ring |
| 0.10 | 67 % | sustained **±1 buffer** limit cycle, **P = 420 ms** |
| 0.1256 | 84 % | sustained ±1 limit cycle, P ≈ 420 ms |
| 0.15 | 100 % | ±1 limit cycle **plus clipping** — the request falls below `U_MIN`, the pace pins at 80 ms (435 clipped samples, `u_min = 0.046`) |

Two results:

- **The empirical boundary is between 0.04 and 0.10 — below the linear closed form.**
  `K_max` is a linear analysis with a continuous measurement. Occupancy is an integer
  buffer, so the loop has an effective ±0.5-buffer deadband and a gain that is stable
  linearly can sustain a ±1 dither. **The linear model predicts the delay correctly and
  is optimistic about the gain by roughly 2×.**
- **The limit cycle is bounded at ±1 buffer in every case** and never comes within 5
  buffers of the pool floor (2) or ceiling (8) — the excursion is set by the measurement
  resolution, not by actuator saturation (except at 0.15, which clips).

### Loop delay: three routes to $d = 11$

| method | value |
|---|---|
| **ring period at the boundary** (autocorrelation of the occupancy error) | **$P = 42\text{ ticks} = 420\text{ ms} \implies d = \frac{P + 2}{4} = 11$** |
| delay accounting | $1 + 3.5 \times \frac{\text{pace}}{T_s} \approx 12.9$, with the $\text{write} \to \text{stamp}$ phase uniform over one transaction $\implies$ an **$11\text{--}15$** range |
| echo lag (`cmd` → `pace_seen`) | $13\text{ samples} = 130\text{ ms}$ — the actuation loop **plus one extra hop** (the master re-stamps its pace into the returned frame) |

The measured $11$ is the best case of the accounting range; the echo lag includes the
return hop. The delay is what it is because **`PRIME_COUNT = 2` puts one buffer ahead of
the stamped one**: $B = \text{PRIME}_{\text{COUNT}} \times T_{\text{txn}}$. Priming deeper makes the dead time worse,
linearly.

$$d = 11 \implies K_{\max} = 2\sin\left(\frac{\pi}{2 \cdot 21}\right) = 0.1495 \implies K_P = 0.04 \text{ is } 27\% \text{ (}3.7\times\text{ margin)}$$

---


## Testing: three layers

### 1. Python reference model — the design is validated before any hardware

[`sim/plant.py`](sim/plant.py) is the plant (`N[k] = N[k−1] + a − d`, delay buffer, clamps
at 0 and `POOL_SIZE` with underrun/overrun counters) and [`sim/pid.py`](sim/pid.py) holds
both controller forms. Both were checked against theory rather than against themselves:

| simulated (`T_d = 2` ticks) | |
|---|---|
| Offset at `K_p` = 0.3 / 0.4 / 0.5 | 0.667 / 1.503 / 1.897 — formula `r − d/K_p` predicts 0.667 / 1.500 / 2.000 |
| Windup, unclamped vs conditional integration | **49 ticks pinned at the ceiling vs 5** |
| Oscillation period at the boundary | 10.5–11 ticks measured, 10.7 predicted, 12 from the continuous formula |

![windup](docs/simulations/windup_test.png)

*Overload recovery: the consumer load is stepped from `d = 5` to `d = 1` after 60 ticks
of saturation. Without anti-windup the integral charges to ~240 and the loop takes 49
ticks to leave the ceiling; with conditional integration, 5.*

![internals](docs/simulations/internals.png)
*The same loop at `K_i = 0.2`: `N` pinned at the ceiling, `u` clamped at 0, and the
integral still climbing — the mechanism the anti-windup clamp removes.*


### 2. C unit tests on target (Unity + FFF), 8 tests

| Test | What it proves |
|---|---|
| `test_pid_matches_python_trace` | the C module replays a Python-generated `(N, u)` golden vector, element by element |
| `test_pid_clamps_high` / `_low` | output clamps are correct at both rails |
| `test_pid_seed_no_kick` | seeding suppresses the first-tick proportional kick |
| `test_pid_integrates` | constant error raises `u` by `Ki_ts·e` per tick |
| `test_wrong_magic_byte_gets_dropped` | bad magic → `PKT_MALF_MAGIC`, buffers cleared |
| `test_wrong_seq_gets_dropped` | sequence break → `PKT_SEQ_BREAK`, resync, buffers cleared |
| `test_pipeline_MalformedPacket_...` | integration: queue ownership and buffer recycling end to end |

`pid.c` has **zero ESP dependencies** — no `esp_log`, no FreeRTOS, no `esp_timer` — so
the arithmetic is host-testable and the module ports unchanged to another MCU. The
golden vector is generated from the Python model (`sim/dump_trace`) so the two
implementations cannot drift apart silently.

### 3. Hardware benchmark suite — the numbers above

[`sim/benchmark.py`](sim/benchmark.py) turns a UART capture into the results table
(`benchmarks.csv` + markdown); [`sim/plot_sweep.py`](sim/plot_sweep.py) does the
`K_p` sweep and the autocorrelation period; [`sim/kmax_theory.py`](sim/kmax_theory.py)
produces the closed-form curve and the inversion check. These are measurements, not
pass/fail tests, and they are the evidence behind every number quoted here.

---

## Findings worth keeping

- **The floor is quantisation, not the gains.** `N` is an integer, so ±0.5 buffer is the
  sensor resolution; no tuning improves on it. This is also why the practical stability
  boundary is ~2× below the linear closed form.
- **The dead time is state-dependent** because the actuator is a delay — the class of
  problem textbook loops do not have.
- **Priming is a control parameter.** It sets the occupancy floor *and* adds
  `PRIME_COUNT × T_txn` to the loop delay. Priming all 8 buffers removed the plant's
  dynamics entirely.
- **A hidden liveness dependency.** The consumer task was bounded at 30 s by an earlier
  stress-test timer; when it exited, buffers stopped returning, `N` pinned at 8 and the
  pipeline deadlocked. The controller was still running and correct — the plant had
  stopped. Signature: `pace_seen` frozen, `delta_d = 0`, `u` at a rail.
- **Instability is not the only failure mode.** The others are actuator saturation and
  the loop simply not being driven. A flat trace proves nothing about whether the
  controller still *does* anything — the disturbance at t ≈ 29 s does.
- **Diagnostics inside the control loop are part of the plant.** Three `printf`s per 10 s
  cost ~4.3 ms of blocking UART inside a 10 ms period and produced an 11 ms timestamp
  slip. `stat_windows` counting distinguishes that jitter from a genuinely lost sample.

### Crash attribution — honest note

An earlier build crashed at ~49 s. It stopped after the PID task stack went from 4096 to
6144 B, but the measured high-water mark is **2156 B**, so the 4096 B allocation had
~1.9 KB spare. **The stack was not the root cause.** CPU frequency (160 → 240 MHz) and
the console baud rate changed in the same build, and the crash has not recurred across
many 60 s+ runs. Root cause: not definitively identified.

---

## Build and run

`pid_defs.h` holds every tunable with its derivation; `Makefile` pins the toolchain
(`IDF_PATH`, `IDF_PYTHON`) and `unexport IDF_TARGET` so an ambient environment variable
can never override a project's `sdkconfig`.

```powershell
make build                                    # all three projects
make mon-test                                 # Unity tests on the target
make flash-master                             # ESP32,    COM7
make flash-slave                              # ESP32-S3, COM5

make capture-slave CAPTURE_FILE=docs\trace.txt   # raw pyserial, Ctrl+C to stop
make benchmark     CAPTURE_FILE=docs\trace.txt   # -> benchmarks.csv + markdown
make plot-benchmark CAPTURE_FILE=docs\trace.txt  # -> hw_trace.png
make plot-theory                                 # -> kmax_theory.csv + figure
make plot-emp-sweep                              # -> kmax_boundary_sweep.png
```

`capture-slave` uses raw pyserial rather than `idf.py monitor`: monitor block-buffers
stdout when redirected, which silently discards the panic text on Ctrl+C — a lesson
learned while chasing the crash above.

### Repository layout

| path | what |
|---|---|
| `shared/pid/` | the controller — `pid.c/h` (zero ESP deps) and `pid_defs.h` (every tunable + derivation) |
| `shared/utils/` | logging with a mutex, DMA allocation, shared types |
| `spi_master/` | ESP32 producer + actuator |
| `spi_slave/` | ESP32-S3 DMA pump, consumer, control task |
| `test_app/` | Unity + FFF test project |
| `sim/` | Python plant model, both PID forms, capture / benchmark / plotting tools |
| `docs/` | captures, benchmark CSVs, figures |

---

## Roadmap

- **v1.0.0** — SPI/DMA pipeline, double buffering, FreeRTOS queues, ownership, stress testing ✅
- **v1.1.0** — CRC16 validation, sequence tracking ✅
- **v1.2.0** — Unity + FFF test infrastructure ✅
- **v1.3.0** — closed-loop buffer occupancy control ✅
  - occupancy measurement, velocity-form PI, pace command channel
  - dead-time characterisation, stability ceiling, quantisation analysis
  - stability, response-time and disturbance benchmarks
- **v1.4.0** — higher throughput ✅
  - `PKT_SIZE` 16 → 256 B, SCLK 1 → 8 MHz — 458 → 7314 B/s with no control regression
  - closed form vs. discrete-time model, and a hardware `K_p` sweep across the ceiling
- **v1.5.0** *(not planned)* — the next step would be a finer measurement than one
  buffer (a counter of sub-buffer progress), not a better controller: the gain is capped
  by quantisation, not by tuning.

---

## Technology

| Area | Technology |
|---|---|
| MCUs | ESP32 (master) · ESP32-S3 (slave), four cores total |
| Language | C, plus a Python reference model |
| Framework | ESP-IDF 5.5 |
| RTOS | FreeRTOS — 3 tasks, pinned to cores, priorities 4–5 |
| Communication | SPI, DMA, full duplex (command + echo in the payload) |
| Synchronisation | FreeRTOS queues (ownership tokens), mutex for the console |
| Memory | DMA-capable heap, static buffer pool, 0 B drift over 60 s |
| Control | discrete PI, velocity form, `T_s = 10 ms`, `d = 11` ticks, `K_max = 0.1495` |
| Testing | Python plant model, Unity + FFF on target, hardware benchmark suite |