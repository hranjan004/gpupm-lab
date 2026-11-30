# Validation record

Validated on October 24, 2026. These are observed results, not targets or estimates.

## Environment

- Host: Apple Silicon ARM64, macOS/Darwin 24.6.0.
- Native compiler: Apple clang 16.0.0, strict C11 warnings treated as errors.
- Docker engine: 28.0.4; isolated Debian Bookworm ARM64 builder.
- Kernel: Debian Linux `6.1.0-54-arm64`, package `6.1.190-1`.
- Module compiler: GCC 12.2.0; `W=1 KCFLAGS=-Werror`.
- QEMU: 11.1.1, ARM64 `virt`, cortex-a72, TCG, 2 virtual CPUs, 512 MiB RAM.
- Static CLI and model tests run inside the guest; no GPU is attached.

The final pinned Dockerfile rebuilt successfully. The module loaded into the
matching guest kernel, and the guest powered off successfully after its tests.
BTF generation was skipped because the headers package does not supply `vmlinux`;
this did not prevent module build/load. This baseline was recorded locally before the initial GitHub publication;
subsequent hosted CI results are tracked separately in GitHub Actions.

## Observed checks

| Check | Result |
|---|---|
| All 16 P-state pairs and intermediate voltage/frequency ordering | PASS |
| Busy, invalid/read-only register writes, IRQ mask and W1C | PASS |
| 10000 deterministic randomized transitions | PASS |
| 50000 adversarial writes/ticks including thermal events | PASS |
| Asynchronous completion, injected failure, stall recovery, dropped IRQ fallback | PASS |
| CLI malformed/range inputs and complete native demo | PASS |
| Native 8-thread stress, 320 operations | PASS, zero errors |
| Native AddressSanitizer + UndefinedBehaviorSanitizer suite | PASS, no reports |
| Warning-clean Linux module build against matching kernel | PASS |
| Guest sysfs parsing, power cap and thermal safety | PASS |
| Guest 8-thread stress, 400 operations | PASS, zero errors |
| Removal while clients issue requests, then 10 load/unload cycles | PASS |
| Guest diagnostic scan for BUG/WARNING/Oops/KASAN/panic | PASS, no matches |
| Final guest sentinel and host runner exit | GPUPM_GUEST_PASS, exit 0 |

The first guest wrapper incorrectly matched `panic=-1` in the boot command line.
The scan was narrowed to `Kernel panic`; subsequent and final runs passed.
Expected negative tests print errors such as “Invalid argument,” “Input/output
error,” and “Connection timed out.” Those lines in the evidence are intentional.

## Transition latency

Each run uses 200 successful alternating P0/P3 requests after one P3 warmup.
Units are microseconds. Native results below are from an optimized build without
sanitizers. Guest results include the Linux sysfs call and completion path.

| Backend | Mean | p50 | p95 | p99 | Maximum |
|---|---:|---:|---:|---:|---:|
| Native pthread emulator | 3803.240 | 3826.000 | 3898.000 | 4189.000 | 5610.000 |
| Linux sysfs in QEMU TCG | 24053.206 | 24032.992 | 25218.000 | 26578.000 | 30793.008 |

These are software-emulator response times on this host. Kernel jiffy rounding,
workqueue scheduling, TCG execution and host load influence the guest result.
They do not establish NVIDIA GPU DVFS latency, power efficiency, or silicon timing.
No statistical confidence intervals or cross-host performance claims are made.

## Evidence and reproduction

- [Native test output](evidence/native-tests.txt)
- [ASan/UBSan output](evidence/native-sanitizers.txt)
- [Optimized native benchmark CSV](evidence/native-benchmark.csv)
- [Module build output](evidence/kernel-build.txt)
- [Guest kernel/module/initramfs versions and hashes](evidence/guest-build-info.txt)
- [Final guest console](evidence/guest-console.txt)

From the repository root: `make test`; `make sanitize`; `make image`; `make guest`;
then `python3 scripts/run-qemu.py`. `make sanitize` cleans build artifacts, so
assemble the guest afterward. The runner stores the latest console in
`build/guest/console.log`. Checked-in evidence is this run's record and is not
automatically overwritten by future runs.

## Boundaries

This validates the shared controller and an actual Linux platform module. It does
not validate real MMIO mapping/order, registered hard IRQ delivery, GPU firmware,
physical sensors/regulators, or suspend/resume. Software IRQ delivery invokes a
handler directly from workqueue context. Native sanitizers do not instrument the
kernel. Lockdep, KASAN/KCSAN, ThreadSanitizer, other kernels/architectures, Secure
Boot signing and hardware tests have not been run. The finite stress run cannot
prove absence of all lifetime or concurrency bugs.
