/* SPDX-License-Identifier: GPL-2.0-only */
#include "emulator.h"
#include <assert.h>
#include <stdio.h>
static void finish(struct pm_model *m)
{
	unsigned i = 0;
	while (pm_read(m, PM_STATUS) & PM_BUSY) {
		assert(i++ < 8);
		pm_tick(m);
		assert(pm_invariant(m));
	}
}
static void go(struct pm_model *m, unsigned target)
{
	assert(pm_write(m, PM_TARGET, target) == PM_OK);
	assert(pm_write(m, PM_COMMAND, PM_START) == PM_OK);
	finish(m);
	assert(pm_read(m, PM_CURRENT) == target);
}
int main(void)
{
	struct pm_model m, snapshot;
	struct emulator e;
	unsigned a, b, i, seed = 42;
	pm_init(&m);
	assert(pm_read(&m, PM_ID) == PM_MAGIC);
	assert(pm_invariant(&m));
	for (a = 0; a < 4; a++)
		for (b = 0; b < 4; b++) {
			go(&m, a);
			assert(pm_write(&m, PM_TARGET, b) == PM_OK);
			assert(pm_write(&m, PM_COMMAND, PM_START) == PM_OK);
			assert(pm_write(&m, PM_TARGET, 0) == PM_EBUSY);
			assert(pm_write(&m, PM_LIMIT, 100) == PM_EBUSY);
			assert(pm_write(&m, PM_COMMAND, PM_START) == PM_EBUSY);
			pm_tick(&m);
			assert(pm_invariant(&m));
			if (b < a)
				assert(pm_read(&m, PM_VOLT) == pm_states[b].mv);
			if (b > a)
				assert(pm_read(&m, PM_FREQ) == pm_states[b].mhz);
			finish(&m);
			assert(pm_read(&m, PM_CURRENT) == b);
			assert(pm_irq_pending(&m));
			assert(pm_write(&m, PM_IRQ_MASK, 0) == PM_OK);
			assert(!pm_irq_pending(&m));
			assert(pm_write(&m, PM_IRQ_MASK, 3) == PM_OK);
			assert(pm_irq_pending(&m));
			assert(pm_write(&m, PM_IRQ_STATUS, 3) == PM_OK);
			assert(!pm_irq_pending(&m));
		}
	puts("PASS all 16 transitions, DVFS ordering, busy rejection, IRQ mask/W1C");
	snapshot = m;
	assert(pm_write(&m, PM_TARGET, 4) == PM_EINVAL);
	assert(pm_write(&m, PM_TARGET, 0xffffffffu) == PM_EINVAL);
	assert(pm_write(&m, PM_LIMIT, 34) == PM_EINVAL);
	assert(pm_write(&m, PM_LIMIT, 251) == PM_EINVAL);
	assert(pm_write(&m, PM_TEMP, 125001) == PM_EINVAL);
	assert(pm_write(&m, PM_ID, 1) == PM_EINVAL);
	assert(pm_write(&m, 3, 1) == PM_EINVAL);
	assert(pm_read(&m, 3) == 0xffffffffu);
	for (i = 0; i < PM_REG_BYTES / 4; i++)
		assert(m.r[i] == snapshot.r[i]);
	go(&m, 0);
	assert(pm_write(&m, PM_LIMIT, 70) == PM_OK);
	assert(pm_read(&m, PM_CURRENT) == 3);
	assert(pm_invariant(&m));
	assert(pm_write(&m, PM_TARGET, 0) == PM_OK);
	assert(pm_write(&m, PM_COMMAND, PM_START) == PM_EPOWER);
	assert(pm_write(&m, PM_LIMIT, 250) == PM_OK);
	assert(pm_write(&m, PM_TEMP, 85000) == PM_OK);
	assert(pm_write(&m, PM_COMMAND, PM_START) == PM_EHOT);
	assert(pm_write(&m, PM_TEMP, 40000) == PM_OK);
	assert(pm_write(&m, PM_COMMAND, PM_START) == PM_OK);
	pm_tick(&m);
	assert(pm_write(&m, PM_TEMP, 95000) == PM_OK);
	assert(pm_read(&m, PM_CURRENT) == 3);
	assert(pm_read(&m, PM_ERROR) == PM_EHOT);
	pm_tick(&m);
	assert(pm_read(&m, PM_CURRENT) == 3);
	assert(pm_invariant(&m));
	puts("PASS invalid register/value isolation, power clamp, thermal trip during transition");
	pm_init(&m);
	for (i = 0; i < 10000; i++) {
		seed = 1664525u * seed + 1013904223u;
		go(&m, (seed >> 16) % 4);
	}
	puts("PASS 10000 deterministic randomized transitions and voltage invariant");
	/* Adversarial register traffic includes asynchronous temperature writes. */
	for (i = 0; i < 50000; i++) {
		static const unsigned regs[] = {PM_TARGET, PM_LIMIT,   PM_TEMP,
						PM_FAULT,  PM_COMMAND, PM_IRQ_STATUS};
		unsigned reg, value;
		seed = 1664525u * seed + 1013904223u;
		reg = regs[(seed >> 16) % 6];
		value = seed >> 8;
		if (reg == PM_TARGET)
			value %= 6;
		if (reg == PM_LIMIT)
			value %= 300;
		if (reg == PM_TEMP)
			value %= 130000;
		if (reg == PM_FAULT)
			value %= 10;
		if (reg == PM_COMMAND)
			value = value % 3 + 1;
		(void)pm_write(&m, reg, value);
		pm_tick(&m);
		assert(pm_invariant(&m));
	}
	puts("PASS 50000 adversarial register writes, ticks and asynchronous thermal events");
	assert(!emu_init(&e));
	assert(emu_set(&e, PM_TARGET, 0) == PM_OK);
	assert(emu_set(&e, PM_FAULT, PM_FAULT_FAIL) == PM_OK);
	assert(emu_set(&e, PM_TARGET, 1) == PM_EIO);
	emu_snapshot(&e, &m);
	assert(pm_read(&m, PM_CURRENT) == 3);
	assert(emu_set(&e, PM_FAULT, PM_FAULT_STALL) == PM_OK);
	assert(emu_set(&e, PM_TARGET, 0) == PM_ETIMEOUT);
	assert(e.timeouts == 1);
	assert(emu_set(&e, PM_FAULT, 0) == PM_OK);
	assert(emu_set(&e, PM_TARGET, 0) == PM_OK);
	assert(emu_set(&e, PM_FAULT, PM_FAULT_DROP_IRQ) == PM_OK);
	assert(emu_set(&e, PM_TARGET, 3) == PM_OK);
	assert(e.lost_irqs == 1);
	assert(emu_set(&e, PM_FAULT, 0) == PM_OK);
	assert(emu_set(&e, PM_TARGET, 0) == PM_OK);
	emu_destroy(&e);
	puts("PASS asynchronous completion, error, timeout recovery, dropped IRQ fallback");
	return 0;
}
