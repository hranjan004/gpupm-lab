/* SPDX-License-Identifier: GPL-2.0-only */
#define _POSIX_C_SOURCE 200809L
#include "emulator.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <limits.h>
static struct emulator emu;
static int native;
static const char *root = "/sys/devices/platform/gpupm-emu";
static unsigned number(const char *s)
{
	char *end;
	unsigned long v;
	errno = 0;
	v = strtoul(s, &end, 10);
	if (errno || !*s || *end || *s == '-' || v > UINT_MAX) {
		fprintf(stderr, "invalid unsigned integer: %s\n", s);
		exit(2);
	}
	return (unsigned)v;
}
static int set(unsigned reg, unsigned value)
{
	char path[4096], buf[32];
	const char *name;
	int fd, n, r = 0;
	ssize_t written;
	if (native) {
		r = emu_set(&emu, reg, value);
		if (r)
			fprintf(stderr, "controller error=%d\n", r);
		return r;
	}
	switch (reg) {
	case PM_TARGET:
		name = "pstate";
		break;
	case PM_LIMIT:
		name = "power_limit";
		break;
	case PM_TEMP:
		name = "temperature";
		break;
	default:
		name = "fault";
		break;
	}
	if (snprintf(path, sizeof(path), "%s/%s", root, name) >= (int)sizeof(path))
		return 1;
	fd = open(path, O_WRONLY);
	if (fd < 0) {
		perror(path);
		return 1;
	}
	n = snprintf(buf, sizeof(buf), "%u\n", value);
	written = write(fd, buf, (size_t)n);
	if (written != n) {
		if (written >= 0)
			errno = EIO;
		perror(name);
		r = 1;
	}
	if (close(fd)) {
		perror("close");
		r = 1;
	}
	return r;
}
static int status(void)
{
	struct pm_model m;
	char path[4096], buf[1024];
	FILE *f;
	if (native) {
		emu_snapshot(&emu, &m);
		printf("pstate=%u target=%u limit_w=%u temp_mc=%u status=%u error=%u mhz=%u mv=%u "
		       "sequence=%u transitions=%lu timeouts=%lu lost_irqs=%lu\n",
		       pm_read(&m, PM_CURRENT), pm_read(&m, PM_TARGET), pm_read(&m, PM_LIMIT),
		       pm_read(&m, PM_TEMP), pm_read(&m, PM_STATUS), pm_read(&m, PM_ERROR),
		       pm_read(&m, PM_FREQ), pm_read(&m, PM_VOLT), pm_read(&m, PM_SEQUENCE),
		       emu.transitions, emu.timeouts, emu.lost_irqs);
		return 0;
	}
	if (snprintf(path, sizeof(path), "%s/status", root) >= (int)sizeof(path))
		return 1;
	f = fopen(path, "r");
	if (!f) {
		perror(path);
		return 1;
	}
	while (fgets(buf, sizeof(buf), f))
		fputs(buf, stdout);
	{
		int r = ferror(f);
		fclose(f);
		return r ? 1 : 0;
	}
}
static double now_us(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000.0 + t.tv_nsec / 1000.0;
}
static int compare(const void *a, const void *b)
{
	double x = *(const double *)a, y = *(const double *)b;
	return (x > y) - (x < y);
}
static int bench(unsigned count)
{
	double *samples, sum = 0;
	unsigned i;
	if (!count || count > 100000)
		return 2;
	samples = calloc(count, sizeof(*samples));
	if (!samples)
		return 1;
	/* Warm up, then alternate actual transitions rather than no-op requests. */
	if (set(PM_TARGET, 3)) {
		free(samples);
		return 1;
	}
	for (i = 0; i < count; i++) {
		double start = now_us();
		if (set(PM_TARGET, (i & 1) ? 3 : 0)) {
			free(samples);
			return 1;
		}
		samples[i] = now_us() - start;
		sum += samples[i];
	}
	qsort(samples, count, sizeof(*samples), compare);
	printf(
	    "backend,samples,mean_us,p50_us,p95_us,p99_us,max_us\n%s,%u,%.3f,%.3f,%.3f,%.3f,%.3f\n",
	    native ? "native-emulator" : "linux-sysfs", count, sum / count,
	    samples[(count - 1) / 2], samples[((size_t)count * 95 + 99) / 100 - 1],
	    samples[((size_t)count * 99 + 99) / 100 - 1], samples[count - 1]);
	free(samples);
	return 0;
}
struct stress_arg {
	unsigned count, id, errors;
};
static void *stress_worker(void *arg)
{
	struct stress_arg *a = arg;
	unsigned i;
	for (i = 0; i < a->count; i++)
		if (set(PM_TARGET, (i + a->id) % 4))
			a->errors++;
	return NULL;
}
static int stress(unsigned threads, unsigned count)
{
	pthread_t ids[32];
	struct stress_arg args[32];
	unsigned i, created = 0, errors = 0;
	if (!threads || threads > 32 || !count || count > 100000)
		return 2;
	for (i = 0; i < threads; i++) {
		args[i] = (struct stress_arg){count, i, 0};
		if (pthread_create(&ids[i], NULL, stress_worker, &args[i])) {
			errors++;
			break;
		}
		created++;
	}
	for (i = 0; i < created; i++) {
		pthread_join(ids[i], NULL);
		errors += args[i].errors;
	}
	printf("stress threads=%u operations=%u errors=%u\n", created, created * count, errors);
	if (status())
		errors++;
	return errors ? 1 : 0;
}
static void usage(void)
{
	fprintf(stderr, "Usage: pmctl [--emulate | --sysfs PATH] status | set P | limit W | temp "
			"MC | fault MASK | bench N | stress THREADS N | demo\nNative mode starts a "
			"fresh controller per invocation; demo keeps a single session.\n");
}
int main(int argc, char **argv)
{
	int i = 1, r = 2;
	const char *cmd;
	if (i < argc && !strcmp(argv[i], "--emulate")) {
		native = 1;
		i++;
	} else if (i < argc && !strcmp(argv[i], "--sysfs")) {
		if (++i >= argc) {
			usage();
			return 2;
		}
		root = argv[i++];
	}
	if (i >= argc) {
		usage();
		return 2;
	}
	if (native && emu_init(&emu))
		return 1;
	cmd = argv[i++];
	if (!strcmp(cmd, "status") && i == argc)
		r = status();
	else if (!strcmp(cmd, "bench") && i + 1 == argc)
		r = bench(number(argv[i]));
	else if (!strcmp(cmd, "stress") && i + 2 == argc)
		r = stress(number(argv[i]), number(argv[i + 1]));
	else if (!strcmp(cmd, "demo") && i == argc) {
		r = status();
		if (!r)
			r = set(PM_TARGET, 0);
		if (!r)
			r = status();
		if (!r)
			r = set(PM_LIMIT, 70);
		if (!r)
			r = status();
		if (!r)
			r = set(PM_TARGET, 2);
		if (!r)
			r = status();
	} else if (i + 1 == argc) {
		unsigned reg;
		if (!strcmp(cmd, "set"))
			reg = PM_TARGET;
		else if (!strcmp(cmd, "limit"))
			reg = PM_LIMIT;
		else if (!strcmp(cmd, "temp"))
			reg = PM_TEMP;
		else if (!strcmp(cmd, "fault"))
			reg = PM_FAULT;
		else {
			usage();
			if (native)
				emu_destroy(&emu);
			return 2;
		}
		r = set(reg, number(argv[i]));
	} else
		usage();
	if (native)
		emu_destroy(&emu);
	return r ? 1 : 0;
}
