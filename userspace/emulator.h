/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef EMULATOR_H
#define EMULATOR_H
#include <pthread.h>
#include "pm_model.h"
struct emulator {
	struct pm_model hw;
	pthread_mutex_t transaction, regs;
	pthread_cond_t event;
	int stop, signaled;
	unsigned long transitions, timeouts, lost_irqs;
};
int emu_init(struct emulator *e);
void emu_destroy(struct emulator *e);
int emu_set(struct emulator *e, unsigned reg, unsigned value);
void emu_snapshot(struct emulator *e, struct pm_model *out);
#endif
