# Architecture and synchronization

```text
pmctl (C) -- write/read --> platform-device sysfs
                               |
                         transaction mutex
                               |
                      register accessor interface
                               |
                   shared C controller register bank
                               ^
                     delayed work (one tick)
                               |
                 software IRQ handler: ack + complete
                               |
                      completion waiter wakes
```

The same `core/pm_model.c` is compiled into the kernel module and native tests.
The model owns register semantics, admissibility, voltage/frequency sequencing,
and safe fallback. It contains no allocation, sleeping, OS calls, or locks. The
host must serialize accesses. `kernel/model.c` is a build adapter to compile the
shared implementation with kernel headers, rather than a fork of the logic.

The native runtime wraps the model with POSIX threads and condition variables.
It creates and joins a tick worker per transaction. Native timeout waits use a
realtime-clock condition deadline; benchmark durations use CLOCK_MONOTONIC.
Changing the host wall clock during a native wait can affect that timeout. The
Linux driver uses kernel completion timeouts and monotonic ktime measurements.

## Lock and lifetime rules

- **Transaction mutex** covers every sysfs operation and removal. At most one
  command owns the device's completion. Lock order is transaction then registers.
- **Register spinlock with irqsave** protects the bank against the tick worker and
  IRQ handler. Neither acquires the transaction mutex. No blocking wait occurs
  under the spinlock.
- **Completion** is embedded in the device allocation. Before reinitialization,
  the previous worker is synchronously drained. It is also drained after every
  wait, including timeout, before status recovery or return.
- **Delayed work** only ticks the model, delivers the software IRQ, and reschedules
  itself if BUSY. `cancel_delayed_work_sync` drains the current callback and any
  self-requeued work. The callback does not need the transaction mutex, avoiding
  a cancel-versus-mutex deadlock.
- **Removal** relies on the driver core removing `dev_groups` and draining active
  sysfs callbacks before its remove callback. Removal then holds the transaction
  mutex, stops work, and forces P3. Device-managed memory is freed afterward.
  Requests attempting to open removed attributes fail normally.

Completion is signalled only after register status is committed and the IRQ latch
is acknowledged. `IRQ_NONE` handles an empty/masked/suppressed notification.
The handler is called directly by workqueue context, not registered with the IRQ
subsystem. Spinlock use keeps its register access contract suitable for an IRQ
backend, but does not validate real hard-IRQ execution.

## Why software registers rather than fake MMIO pointers?

Normal RAM cannot reliably emulate side effects simply by calling `readl` and
`writel`. Accessors implement START, W1C, validation and device progression
explicitly. This slice has no hardware resource and therefore no `ioremap` call.
A future QEMU MMIO device would implement the same register contract on a guest
physical range, use a platform/Device Tree resource and IRQ, and replace model
accesses in the driver with bus operations. It must independently validate device
write ordering and posted-write flushes. No bus-ordering claim follows from the
current software lock tests.

## Deliberate policy choices

The driver serializes host requests instead of cancelling an earlier request when
a new one arrives. This makes response ownership and recovery deterministic.
Admission failures do not move hardware. Device faults and stalled transitions
fall back to P3 instead of attempting to restore a potentially unsafe prior state.
A lost notification is recoverable if terminal status proves completion. Temperature
and fault injection are root-only controls intended for development.

## Official references consulted

- [Linux completions](https://docs.kernel.org/scheduler/completion.html): completion
  lifetime must outlive asynchronous users, including on timeout, and reinitializing
  a completion requires excluding racing waits.
- [Linux device I/O](https://docs.kernel.org/driver-api/device-io.html): MMIO accessors
  and ordering, including the need for device read-back to flush posted writes on
  relevant buses. These requirements apply to the future physical bus backend.

The project targets the tested Linux 6.1 kernel; latest online documentation was
used to cross-check synchronization concepts, not as proof of cross-version builds.

## Native Mac and FPGA paths

The local dashboard now provides two explicit backends: a persistent C emulator
loaded through `userspace/bridge.c`, and a UART register transport to the new
Verilog implementation. Both expose the same register names to the frontend.
The Mac's OS information is read-only and separate from modeled controller data.
The FPGA backend polls status; it is not wired into the Linux platform module.
See [dashboard architecture](../dashboard/README.md) and [FPGA protocol](../fpga/README.md).
