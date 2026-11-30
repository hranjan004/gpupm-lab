# Engineering and portfolio discussion

## What this project demonstrates

A firmware-like controller owns intermediate electrical states; the driver owns
request serialization, waiting, recovery and its user-facing contract. Keeping
those responsibilities separate makes fault injection and pre-silicon validation
possible without a GPU. This resembles the architectural problem space of GPU
power/performance management without copying or claiming a vendor interface.

Useful demonstration sequence:

1. Run the native demo to explain P-state and power-budget policy.
2. Walk through the all-pairs transition tests and the voltage/frequency invariant.
3. Boot the Linux guest; point out the real module's timeout, concurrent callers,
   teardown, and lost-notification recovery checks.
4. Compare native versus guest latency while explaining jiffy quantization,
   scheduling overhead, and why neither number measures silicon.
5. Describe the missing hardware backend, thermal plant, governor and PM lifecycle.

## Tests and acceptance criteria

`make test` requires strict warning-clean C builds, model assertions, eight
concurrent native clients and a benchmark. `make sanitize` rebuilds native tests
with AddressSanitizer and UndefinedBehaviorSanitizer; it deletes `build/` first,
so run it before assembling the guest or rebuild guest artifacts afterward.
Assertions must remain enabled: don't build tests with `-DNDEBUG`.

The model tests cover all state pairs, intermediate ordering, rejected writes,
register access restrictions, IRQ masks/W1C, power limiting, hot admission,
mid-flight thermal emergency, 10000 randomized transitions, and 50000 adversarial
register writes/ticks. The asynchronous runtime tests inject completion failure,
controller failure and stalls, then verify recovery.

The guest boots a matching Linux kernel and module, tests sysfs parsing and
errors, uses 8 threads for 400 transitions, benchmarks 200 transitions, removes
the module during active clients, and reloads it 10 times. Errors from those
clients during removal are expected. The guest must finish, remove the device,
and show no kernel diagnostics; client errors are not themselves proof of safety.
This finite stress run is evidence, not a proof that all races are absent.

Latency uses CLOCK_MONOTONIC around alternating P0/P3 operations after a P3
warmup. Output reports mean, lower median, nearest-rank p95/p99 and max, in µs.
All samples must succeed. No samples are discarded. Counts are bounded to 100000;
stress uses 1–32 threads and 1–100000 operations each. Benchmarks should start with
250 W, 40000 m°C and fault mask zero. The CLI does not silently override those
settings. Contended stress measures correctness rather than latency percentiles.

## Extension plan

- Add a QEMU sysbus controller and Device Tree binding, then real GIC delivery.
- Add an event trace ring to inspect each clock/voltage step from Linux.
- Separate policy and mechanism further with a workload-aware governor and a
  thermal RC model; measure energy/latency tradeoffs with an explicit model.
- Integrate runtime/system suspend and define restore semantics before enabling it.
- Run lockdep, KASAN, KCSAN, longer randomized schedules and cross-architecture CI.
- Replace illustrative budget thresholds with measured or justified hardware data
  only when a suitable open device interface and hardware are available.

## Repository hygiene

Build artifacts are isolated from source control. Generated
binaries, guest images and module build intermediates are ignored. The builder
image is named `gpupm-lab-builder:bookworm`; containers use `--rm`. The GitHub workflow runs native validation and module
compilation; full guest validation remains an explicit local command.
