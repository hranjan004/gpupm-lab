#ifndef RECOVERY_H
#define RECOVERY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define REC_TASKS 3
#define REC_CHUNK 256
#define REC_TRANSFER_TIMEOUT_MS 15000
#define REC_STALE_MS 10000
#define REC_CONFIRM_MS 15000
#define REC_DEADLINE_MS 25000
typedef enum { REC_WAIT, REC_CONFIRM, REC_FAIL } rec_decision;
typedef struct { uint64_t start, last[REC_TASKS]; unsigned seen; bool selftest; } rec_health;
void rec_health_init(rec_health *h, uint64_t now, bool selftest);
void rec_beat(rec_health *h, unsigned task, uint64_t now);
rec_decision rec_evaluate(const rec_health *h, uint64_t now);
typedef struct {
 int (*begin)(void *, size_t, const uint8_t[32]);
 int (*write)(void *, const uint8_t *, size_t);
 /* finish consumes backend handle even on failure; validates hash AND native image. */
 int (*finish)(void *);
 int (*select)(void *);
 void (*abort)(void *);
} rec_backend;
typedef struct { rec_backend io; void *ctx; size_t size, received; uint64_t last; bool active, selected; } rec_update;
void rec_update_init(rec_update *u, rec_backend io, void *ctx);
int rec_begin(rec_update *u, size_t size, size_t capacity, const uint8_t sha[32], uint64_t now, bool ready);
int rec_write(rec_update *u, size_t offset, const uint8_t *data, size_t n, uint64_t now);
int rec_finish(rec_update *u);
void rec_abort(rec_update *u);
bool rec_expire(rec_update *u, uint64_t now);
bool rec_weather_parse(const char *s, float *temperature, float *humidity);
uint8_t rec_crc8(const uint8_t *data, size_t n);
#endif
