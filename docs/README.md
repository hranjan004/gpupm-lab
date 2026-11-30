# Engineering guide

[Project overview](../README.md) · [Register contract](SPEC.md) · [Architecture](ARCHITECTURE.md) · [Validation](VALIDATION.md)

This guide connects the controller contract, driver implementation and test
results. Start with the executable native model, then use the Linux guest to
inspect the same state machine under kernel scheduling and lifecycle rules.

## Mac and FPGA extension

Use [the local dashboard](../dashboard/README.md) to operate a persistent native C
controller on macOS. The [FPGA implementation](../fpga/README.md) adds Verilog and
a USB UART transport, with [separate validation results](MAC-FPGA-VALIDATION.md).
The physical board has been inspected only; programming is explicit and separate.

## 1. Understand the electrical sequence

![Model-derived voltage and frequency sequence](assets/dvfs-sequence.gif)

[Static alternative](assets/dvfs-sequence-still.png) · [CSV trace](assets/transition-trace.csv)

The invariant is simple: the instantaneous voltage must support the instantaneous
frequency. On an upshift, establish voltage before clock; on a downshift, reduce
clock before voltage. The model enforces the order at each tick, and tests assert
the invariant between ticks rather than checking only the final P-state.

Read [SPEC.md](SPEC.md) for the four states, the 0x38-byte register bank, START and
ABORT behavior, IRQ mask/W1C semantics, temperature thresholds and error mapping.
Then read [pm_model.c](../core/pm_model.c), which implements those rules without
OS calls, allocation or internal locking.

## 2. Follow a Linux request

A sysfs callback parses an unsigned value and takes the transaction mutex. A
P-state request validates TARGET, submits START and schedules delayed work. The
worker progresses the model and invokes the software IRQ handler. That handler
acknowledges the interrupt latch and signals the completion. The waiting callback
drains work, inspects the terminal status and returns a byte count or errno.

The important boundary is worker lifetime: a timeout cannot permit an old callback
to signal a later request's completion. The driver synchronously drains old work
before completion reuse, after a wait, and before teardown.

Read [ARCHITECTURE.md](ARCHITECTURE.md) for lock ordering and lifecycle assumptions,
then inspect [pm_driver.c](../kernel/pm_driver.c). IRQ delivery here is a direct
software callback; real GIC routing and MMIO bus ordering are outside this backend.

## 3. Reproduce the validation

![Recorded Linux guest validation](assets/guest-validation.gif)

[Static alternative](assets/guest-validation-still.png) · [Full guest console](evidence/guest-console.txt)

```sh
# From the repository root
make test
make sanitize
make image
make guest
python3 scripts/run-qemu.py
```

`make sanitize` cleans the build directory; assemble the guest afterward. The
native tests exercise model behavior, parsing and contention. The guest tests
load an actual module, exercise sysfs, inject faults, remove it while clients are
active and reload it repeatedly. The runner requires an explicit success marker
and checks for kernel diagnostic markers before reporting success.

Use [VALIDATION.md](VALIDATION.md) to distinguish observed results from untested
areas. Sanitizer success for the userspace model does not imply kernel KASAN,
KCSAN or lockdep coverage.

## 4. Inspect failure and recovery

| Symptom | Likely reason | Next step |
|---|---|---|
| `pstate: Numerical result out of range` | Requested state exceeds the power budget | Inspect status; raise the budget or choose a lower state |
| `pstate: Resource temporarily unavailable` | Temperature blocks a performance increase | Inspect `temp_mc`; reduce injected temperature or downshift |
| `pstate: Input/output error` | FAIL fault is enabled | Set `fault 0` and retry |
| `pstate: Connection timed out` | STALL fault or worker unable to finish by deadline | Inspect status and timeout counter; clear fault and retry |
| Successful request but `lost_irqs` increases | DROP_IRQ suppressed notification | Clear fault; inspect terminal-status fallback behavior |
| CLI cannot find `status` | Module not loaded or wrong sysfs path | Check module load; use `--sysfs PATH` when appropriate |
| `insmod` reports invalid module format | Kernel/header build mismatch | Use the matching guest or rebuild against the running kernel |
| Kernel module signature rejected | Host signing policy | Use the disposable guest or the host's signing procedure |
| Docker ARM64 executable format error | Missing cross-architecture execution support | Use Docker Desktop/binfmt support or an ARM64 builder |
| QEMU runner times out | Slow emulation or a guest failure | Read `build/guest/console.log`; increase `--timeout` only after diagnosis |

The injected temperature, power limit and fault mask survive controller aborts.
Clear faults explicitly; the CLI intentionally does not reset controls before a
benchmark. Native emulation starts a fresh device per CLI process.

## 5. Explain the measurements

The CLI times complete user-visible requests using CLOCK_MONOTONIC. The driver
also reports the last accepted transition's duration, excluding time waiting for
the transaction mutex. Comparing those numbers helps separate queueing and syscall
overhead from the controller wait. The current benchmark runs uncontended,
alternating P0/P3 requests; concurrency stress is a separate correctness test.

The recorded numbers demonstrate the measurement pipeline, not GPU performance.
The [validation record](VALIDATION.md) states the environment, exact percentiles,
command counts and missing instrumentation.

## Reading and source map

| Question | Read |
|---|---|
| What is the hardware/software contract? | [Register and ABI specification](SPEC.md) |
| Why are these locks and completion rules needed? | [Architecture](ARCHITECTURE.md) |
| Which results were actually observed? | [Validation and logs](VALIDATION.md) |
| What would make this a real bus-backed device? | [Development and extension plan](DEVELOPMENT.md) |
| How do the animations relate to execution? | [Asset provenance and regeneration](assets/README.md) |
| Where are the adversarial model checks? | [Model tests](../tests/test_model.c) |
| Where is kernel integration exercised? | [Guest test script](../tests/guest-test.sh) |

## ESP32 firmware lifecycle extension

See the [embedded firmware guide](../embedded/firmware-recovery/README.md) for the
separate ESP32-C3 application, host updater, fault tests and recovery procedure.
Its build/model evidence is separate from the physically verified FPGA results.
