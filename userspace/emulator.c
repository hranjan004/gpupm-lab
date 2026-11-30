/* SPDX-License-Identifier: GPL-2.0-only */
#define _POSIX_C_SOURCE 200809L
#include "emulator.h"
#include <errno.h>
#include <time.h>
#include <string.h>
static void *worker(void *arg)
{
	struct emulator *e = arg;
	const struct timespec step = {0, 1000000};
	for (;;) {
		nanosleep(&step, NULL);
		pthread_mutex_lock(&e->regs);
		if (e->stop) {
			pthread_mutex_unlock(&e->regs);
			break;
		}
		pm_tick(&e->hw);
		if (pm_irq_pending(&e->hw)) {
			pm_write(&e->hw, PM_IRQ_STATUS, 3);
			e->signaled = 1;
			pthread_cond_signal(&e->event);
		}
		if (!(pm_read(&e->hw, PM_STATUS) & PM_BUSY)) {
			pthread_mutex_unlock(&e->regs);
			break;
		}
		pthread_mutex_unlock(&e->regs);
	}
	return NULL;
}
int emu_init(struct emulator *e)
{
	int r;
	memset(e, 0, sizeof(*e));
	pm_init(&e->hw);
	if ((r = pthread_mutex_init(&e->transaction, NULL)))
		return r;
	if ((r = pthread_mutex_init(&e->regs, NULL))) {
		pthread_mutex_destroy(&e->transaction);
		return r;
	}
	if ((r = pthread_cond_init(&e->event, NULL))) {
		pthread_mutex_destroy(&e->regs);
		pthread_mutex_destroy(&e->transaction);
	}
	return r;
}
void emu_destroy(struct emulator *e)
{
	pthread_cond_destroy(&e->event);
	pthread_mutex_destroy(&e->regs);
	pthread_mutex_destroy(&e->transaction);
}
int emu_set(struct emulator *e, unsigned reg, unsigned value)
{
	pthread_t thread;
	struct timespec deadline;
	int r;
	unsigned status;
	pthread_mutex_lock(&e->transaction);
	pthread_mutex_lock(&e->regs);
	r = pm_write(&e->hw, reg, value);
	if (r || reg != PM_TARGET)
		goto out;
	r = pm_write(&e->hw, PM_COMMAND, PM_START);
	if (r)
		goto out;
	e->stop = 0;
	e->signaled = 0;
	clock_gettime(CLOCK_REALTIME, &deadline);
	deadline.tv_nsec += 100000000;
	if (deadline.tv_nsec >= 1000000000) {
		deadline.tv_sec++;
		deadline.tv_nsec -= 1000000000;
	}
	if (pthread_create(&thread, NULL, worker, e)) {
		pm_write(&e->hw, PM_COMMAND, PM_ABORT);
		r = PM_EIO;
		goto out;
	}
	while (!e->signaled) {
		int err = pthread_cond_timedwait(&e->event, &e->regs, &deadline);
		if (err == ETIMEDOUT)
			break;
		if (err) {
			r = PM_EIO;
			break;
		}
	}
	e->stop = 1;
	pthread_mutex_unlock(&e->regs);
	pthread_join(thread, NULL);
	pthread_mutex_lock(&e->regs);
	status = pm_read(&e->hw, PM_STATUS);
	if (status & PM_BUSY) {
		pm_write(&e->hw, PM_COMMAND, PM_ABORT);
		e->timeouts++;
		r = PM_ETIMEOUT;
	} else if (status & PM_FAILED)
		r = (int)pm_read(&e->hw, PM_ERROR);
	else if (status & PM_DONE) {
		e->transitions++;
		if (!e->signaled)
			e->lost_irqs++;
	} else
		r = PM_EIO;
	pm_write(&e->hw, PM_IRQ_STATUS, 3);
out:
	pthread_mutex_unlock(&e->regs);
	pthread_mutex_unlock(&e->transaction);
	return r;
}
void emu_snapshot(struct emulator *e, struct pm_model *out)
{
	pthread_mutex_lock(&e->transaction);
	pthread_mutex_lock(&e->regs);
	*out = e->hw;
	pthread_mutex_unlock(&e->regs);
	pthread_mutex_unlock(&e->transaction);
}
