/* SPDX-License-Identifier: GPL-2.0-only */
/* Opaque ABI for the local dashboard; the controller remains implemented in C. */
#include <stdlib.h>
#include <stdint.h>
#include "emulator.h"

void *gpupm_open(void)
{
	struct emulator *e = calloc(1, sizeof(*e));
	if (!e) return NULL;
	if (emu_init(e)) { free(e); return NULL; }
	return e;
}
void gpupm_close(void *handle)
{
	struct emulator *e = handle;
	if (e) { emu_destroy(e); free(e); }
}
int gpupm_set(void *handle, uint32_t reg, uint32_t value)
{
	if (!handle) return PM_EINVAL;
	return emu_set(handle, reg, value);
}
int gpupm_snapshot(void *handle, uint32_t *regs, uint64_t *stats)
{
	struct emulator *e = handle;
	unsigned i;
	if (!e || !regs || !stats) return PM_EINVAL;
	pthread_mutex_lock(&e->transaction);
	pthread_mutex_lock(&e->regs);
	for (i = 0; i < PM_REG_BYTES / 4; i++) regs[i] = e->hw.r[i];
	stats[0] = e->transitions;
	stats[1] = e->timeouts;
	stats[2] = e->lost_irqs;
	pthread_mutex_unlock(&e->regs);
	pthread_mutex_unlock(&e->transaction);
	return 0;
}
