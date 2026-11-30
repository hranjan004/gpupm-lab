/* SPDX-License-Identifier: GPL-2.0-only */
/* Produce real controller ticks for the documentation animation. */
#include <stdio.h>
#include "pm_model.h"

static void sample(struct pm_model *model, unsigned tick)
{
	printf("%u,%u,%u,%u,%u,%u\n", tick, pm_read(model, PM_TARGET),
	       pm_read(model, PM_CURRENT), pm_read(model, PM_FREQ),
	       pm_read(model, PM_VOLT), pm_read(model, PM_STATUS));
}

int main(void)
{
	struct pm_model model;
	unsigned tick = 0, leg;
	pm_init(&model);
	puts("tick,target,current,mhz,mv,status");
	sample(&model, tick);
	for (leg = 0; leg < 2; leg++) {
		if (pm_write(&model, PM_TARGET, leg ? 3 : 0) ||
		    pm_write(&model, PM_COMMAND, PM_START))
			return 1;
		sample(&model, ++tick);
		while (pm_read(&model, PM_STATUS) & PM_BUSY) {
			pm_tick(&model);
			if (!pm_invariant(&model))
				return 1;
			sample(&model, ++tick);
		}
	}
	return 0;
}
