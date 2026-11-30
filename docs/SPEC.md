# Controller and userspace specification, version 1

## P-states and policy

| State | Clock MHz | Voltage mV | Required budget W |
|---|---:|---:|---:|
| P0 | 1500 | 950 | 200 |
| P1 | 1000 | 850 | 125 |
| P2 | 600 | 750 | 70 |
| P3 | 300 | 650 | 35 |

Lower P-number means higher performance. These are invented demonstration values,
not NVIDIA specifications. The budget is a static admissibility threshold, not a
wattmeter reading or an energy model. Reset state is P3, 250 W, 40000 m°C.

A request must fit the configured 35–250 W budget. At 85000 m°C and above, a
performance increase is rejected; a same-state or downward request is allowed.
At 95000 m°C and above, telemetry injection immediately forces P3 and raises a
thermal error. Only P3 requests are admitted while this critical temperature
persists. A reduced power cap below the committed state's requirement immediately
forces P3. This is intentionally conservative rather than selecting the fastest
feasible state. Invalid writes do not mutate controller state.

## Register bank

Offsets are bytes, aligned to 4 bytes. Values are unsigned 32-bit. The virtual
bus contract is little-endian; the current C backend passes numeric values and
does not serialize bytes onto a physical bus. Unaligned/out-of-range reads return
`0xffffffff`; writes to unknown/read-only offsets return `PM_EINVAL`.

| Offset | Name | Access | Meaning |
|---:|---|---|---|
| 0x00 | ID | RO | `0x504d0001`, magic and version |
| 0x04 | TARGET | RW | Requested state 0–3; rejected while BUSY |
| 0x08 | CURRENT | RO | Last committed P-state; P3 on safety fallback |
| 0x0c | LIMIT | RW | Budget W, 35–250; rejected while BUSY |
| 0x10 | TEMP | RW emulation | Injected temperature m°C, 0–125000 |
| 0x14 | STATUS | RO | BUSY=1, DONE=2, FAILED=4, THERMAL=8 |
| 0x18 | COMMAND | WO | START=1, ABORT=2; reads return 0 |
| 0x1c | IRQ_STATUS | W1C | DONE=1, ERROR=2; write ones to acknowledge |
| 0x20 | IRQ_MASK | RW | Enabled IRQ bits, 0–3; reset 3 |
| 0x24 | ERROR | RO | Last accepted transaction's terminal error |
| 0x28 | FREQ | RO | Instantaneous clock MHz |
| 0x2c | VOLT | RO | Instantaneous voltage mV |
| 0x30 | SEQUENCE | RO | Accepted START count, wraps modulo 2^32 |
| 0x34 | FAULT | RW emulation | STALL=1, FAIL=2, DROP_IRQ=4; mask 0–7 |

The controller occupies 0x38 bytes. W1C writes ignore bits outside 0–1. Masked
IRQ bits remain latched and become visible when unmasked. DROP_IRQ suppresses
delivery without clearing the latch. FAULT changes are rejected while BUSY;
STALL takes precedence over FAIL if both bits are set. Faults persist until
explicitly cleared, including across ABORT. STATUS/ERROR persist until a new
accepted START, an abort, or a thermal trip. A rejected START leaves terminal
status/error unchanged; the caller receives its error directly. The requested
TARGET may therefore differ from CURRENT after a rejection or fallback.

## Transition algorithm

An accepted START clears old IRQ/status/error, sets BUSY and increments SEQUENCE.
Each tick executes exactly one of these actions, in order:

1. If current clock exceeds target, lower the clock.
2. Otherwise, if voltage is below target, raise the voltage.
3. Otherwise, if clock differs from target, set target clock.
4. Otherwise, if voltage differs from target, lower the voltage.
5. Otherwise, commit CURRENT, clear BUSY, set DONE and latch DONE IRQ.

Normal nontrivial transitions take three ticks; a same-state request takes one.
Nominal tick delay is 1 ms, but kernel jiffy rounding and scheduling can make it
much larger. While BUSY, CURRENT is the last committed state; FREQ and VOLT show
intermediate values. The invariant is voltage >= the minimum voltage for the
instantaneous frequency. Safety fallback lowers frequency before voltage.

FAIL on a tick aborts to P3 with I/O error. STALL leaves BUSY indefinitely until
the driver's 100 ms deadline. ABORT forces P3, records timeout, clears BUSY and
latches ERROR. It preserves power limit, temperature and fault configuration.
After a deadline, the driver drains the worker and inspects status: DONE means
success with a lost IRQ counter, FAILED means its terminal error, and BUSY causes
ABORT and ETIMEDOUT. A completion racing the deadline can thus succeed if the
controller reached a terminal state before the worker was drained. No old work
may signal the next transaction.

## Error mapping

| Controller value | Meaning | Linux errno |
|---:|---|---|
| 0 | Success | 0 |
| 1 | Bad register/value | EINVAL |
| 2 | Busy | EBUSY |
| 3 | Insufficient power budget | ERANGE |
| 4 | Thermal restriction/trip | EAGAIN |
| 5 | Controller fault | EIO |
| 6 | Transition timeout | ETIMEDOUT |

Parsing overflows may produce ERANGE from `kstrtou32`. Host commands queue on the
transaction mutex, so ordinary concurrent sysfs writes do not return EBUSY.
The model-level EBUSY remains tested independently.

## Linux sysfs ABI

Device: `/sys/devices/platform/gpupm-emu`. Scalar inputs are base-10 unsigned
integers with optional trailing newline. Successful writes return their byte
count; failed writes return a negative errno. The CLI returns 0 for success and
nonzero for invalid input or operation failure.

| Attribute | Mode | Payload |
|---|---|---|
| `pstate` | 0200 | Blocking transition to 0–3 |
| `power_limit` | 0200 | Budget 35–250 W |
| `temperature` | 0200 | Emulated sensor input 0–125000 m°C |
| `fault` | 0200 | Fault mask 0–7 |
| `status` | 0444 | One line of `key=value` fields |

Status fields: `pstate target limit_w temp_mc status error mhz mv sequence
transitions timeouts lost_irqs last_ns`. Snapshot reads serialize with writes, so
they show a stable state, not an in-flight waveform. `transitions` counts successful
requests, including no-ops; `timeouts` counts BUSY aborts; `lost_irqs` counts DONE
without notification. `last_ns` covers the last accepted transition's scheduling,
completion wait and worker drain, but excludes time waiting for the transaction
mutex. CLI latency includes syscall and contention overhead as well. There is no
raw MMIO userspace mapping and no ioctl ABI.

Temperature writes via sysfs also serialize with requests. Mid-transition sensor
changes are exercised at the model level, not asynchronously injected through the
kernel sysfs path. This limitation is intentional in this vertical slice.
