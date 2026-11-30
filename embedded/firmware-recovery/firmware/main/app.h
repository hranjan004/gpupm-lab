#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "recovery.h"
enum { TASK_SENSOR, TASK_NETWORK, TASK_CONSOLE };
enum { FAULT_BOOT=1, FAULT_SENSOR, FAULT_NETWORK, FAULT_TASK, FAULT_UPDATE, FAULT_READY, FAULT_SELFTEST };
uint64_t now_ms(void);
void heartbeat(unsigned task, uint32_t work_us);
void fault_log(unsigned code, int detail);
void fault_dump(void);
bool app_ready(void);
void app_planned_restart(void);
bool app_safe(void);
void app_set_stall(int task);
bool app_stalled(int task);
void sensor_task(void *arg);
void network_task(void *arg);
void update_task(void *arg);
void network_configure(const char *ssid,const char *password);
void network_set_outage(bool on);
void sensor_set_fault(bool on);
