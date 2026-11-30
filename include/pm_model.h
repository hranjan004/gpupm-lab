/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PM_MODEL_H
#define PM_MODEL_H
#ifdef __KERNEL__
#include <linux/types.h>
typedef u32 pm_u32;
#else
#include <stdint.h>
typedef uint32_t pm_u32;
#endif
/* Synthetic little-endian, aligned 32-bit MMIO register ABI v1. */
enum pm_reg {
	PM_ID = 0x00,
	PM_TARGET = 0x04,
	PM_CURRENT = 0x08,
	PM_LIMIT = 0x0c,
	PM_TEMP = 0x10,
	PM_STATUS = 0x14,
	PM_COMMAND = 0x18,
	PM_IRQ_STATUS = 0x1c,
	PM_IRQ_MASK = 0x20,
	PM_ERROR = 0x24,
	PM_FREQ = 0x28,
	PM_VOLT = 0x2c,
	PM_SEQUENCE = 0x30,
	PM_FAULT = 0x34,
	PM_REG_BYTES = 0x38
};
#define PM_MAGIC 0x504d0001u
#define PM_BUSY 1u
#define PM_DONE 2u
#define PM_FAILED 4u
#define PM_THERMAL 8u
#define PM_IRQ_DONE 1u
#define PM_IRQ_ERROR 2u
#define PM_START 1u
#define PM_ABORT 2u
#define PM_FAULT_STALL 1u
#define PM_FAULT_FAIL 2u
#define PM_FAULT_DROP_IRQ 4u
enum pm_error { PM_OK, PM_EINVAL, PM_EBUSY, PM_EPOWER, PM_EHOT, PM_EIO, PM_ETIMEOUT };
struct pm_state {
	pm_u32 mhz, mv, watts;
};
extern const struct pm_state pm_states[4];
struct pm_model {
	pm_u32 r[PM_REG_BYTES / 4];
};
void pm_init(struct pm_model *m);
pm_u32 pm_read(const struct pm_model *m, pm_u32 offset);
int pm_write(struct pm_model *m, pm_u32 offset, pm_u32 value);
void pm_tick(struct pm_model *m);
int pm_irq_pending(const struct pm_model *m);
int pm_invariant(const struct pm_model *m);
#endif
