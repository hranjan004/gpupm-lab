/* SPDX-License-Identifier: GPL-2.0-only */
#include "pm_model.h"
#define R(x) m->r[(x) / 4]
const struct pm_state pm_states[4] = {
    {1500, 950, 200}, {1000, 850, 125}, {600, 750, 70}, {300, 650, 35}};
static void safe_state(struct pm_model *m)
{
	/* Clock must fall before voltage. This ordering is part of the contract. */
	R(PM_FREQ) = pm_states[3].mhz;
	R(PM_VOLT) = pm_states[3].mv;
	R(PM_CURRENT) = 3;
}
static void fail(struct pm_model *m, pm_u32 error)
{
	safe_state(m);
	R(PM_ERROR) = error;
	R(PM_STATUS) = PM_FAILED | (error == PM_EHOT ? PM_THERMAL : 0);
	R(PM_IRQ_STATUS) |= PM_IRQ_ERROR;
}
void pm_init(struct pm_model *m)
{
	unsigned int i;
	for (i = 0; i < PM_REG_BYTES / 4; i++)
		m->r[i] = 0;
	R(PM_ID) = PM_MAGIC;
	R(PM_TARGET) = 3;
	R(PM_LIMIT) = 250;
	R(PM_TEMP) = 40000;
	R(PM_IRQ_MASK) = 3;
	safe_state(m);
}
pm_u32 pm_read(const struct pm_model *m, pm_u32 offset)
{
	if ((offset & 3) || offset >= PM_REG_BYTES)
		return 0xffffffffu;
	return m->r[offset / 4];
}
int pm_write(struct pm_model *m, pm_u32 offset, pm_u32 value)
{
	switch (offset) {
	case PM_IRQ_STATUS:
		R(PM_IRQ_STATUS) &= ~(value & 3);
		return PM_OK;
	case PM_IRQ_MASK:
		if (value > 3)
			return PM_EINVAL;
		R(PM_IRQ_MASK) = value;
		return PM_OK;
	case PM_TEMP:
		if (value > 125000)
			return PM_EINVAL;
		R(PM_TEMP) = value;
		if (value >= 95000)
			fail(m, PM_EHOT);
		return PM_OK;
	case PM_FAULT:
		if (value > 7)
			return PM_EINVAL;
		if (R(PM_STATUS) & PM_BUSY)
			return PM_EBUSY;
		R(PM_FAULT) = value;
		return PM_OK;
	case PM_TARGET:
		if (value > 3)
			return PM_EINVAL;
		if (R(PM_STATUS) & PM_BUSY)
			return PM_EBUSY;
		R(PM_TARGET) = value;
		return PM_OK;
	case PM_LIMIT:
		if (value < 35 || value > 250)
			return PM_EINVAL;
		if (R(PM_STATUS) & PM_BUSY)
			return PM_EBUSY;
		R(PM_LIMIT) = value;
		if (pm_states[R(PM_CURRENT)].watts > value)
			safe_state(m);
		return PM_OK;
	case PM_COMMAND:
		if (value == PM_ABORT) {
			fail(m, PM_ETIMEOUT);
			return PM_OK;
		}
		if (value != PM_START)
			return PM_EINVAL;
		if (R(PM_STATUS) & PM_BUSY)
			return PM_EBUSY;
		if (pm_states[R(PM_TARGET)].watts > R(PM_LIMIT))
			return PM_EPOWER;
		if (R(PM_TEMP) >= 85000 && R(PM_TARGET) < R(PM_CURRENT))
			return PM_EHOT;
		if (R(PM_TEMP) >= 95000 && R(PM_TARGET) != 3)
			return PM_EHOT;
		R(PM_STATUS) = PM_BUSY;
		R(PM_ERROR) = PM_OK;
		R(PM_IRQ_STATUS) = 0;
		R(PM_SEQUENCE)++;
		return PM_OK;
	default:
		return PM_EINVAL;
	}
}
void pm_tick(struct pm_model *m)
{
	const struct pm_state *s;
	if (!(R(PM_STATUS) & PM_BUSY))
		return;
	if (R(PM_FAULT) & PM_FAULT_STALL)
		return;
	if (R(PM_FAULT) & PM_FAULT_FAIL) {
		fail(m, PM_EIO);
		return;
	}
	s = &pm_states[R(PM_TARGET)];
	if (R(PM_FREQ) > s->mhz)
		R(PM_FREQ) = s->mhz;
	else if (R(PM_VOLT) < s->mv)
		R(PM_VOLT) = s->mv;
	else if (R(PM_FREQ) != s->mhz)
		R(PM_FREQ) = s->mhz;
	else if (R(PM_VOLT) != s->mv)
		R(PM_VOLT) = s->mv;
	else {
		R(PM_CURRENT) = R(PM_TARGET);
		R(PM_STATUS) = PM_DONE;
		R(PM_IRQ_STATUS) |= PM_IRQ_DONE;
	}
}
int pm_irq_pending(const struct pm_model *m)
{
	return !(R(PM_FAULT) & PM_FAULT_DROP_IRQ) && (R(PM_IRQ_STATUS) & R(PM_IRQ_MASK));
}
int pm_invariant(const struct pm_model *m)
{
	unsigned int i;
	if (R(PM_CURRENT) > 3 || R(PM_TARGET) > 3)
		return 0;
	for (i = 0; i < 4; i++)
		if (R(PM_FREQ) == pm_states[i].mhz)
			return R(PM_VOLT) >= pm_states[i].mv && R(PM_VOLT) <= 950;
	return 0;
}
