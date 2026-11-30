#include "app.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include "esp_ota_ops.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#define LOG_COUNT 16
typedef struct { uint32_t boot,code; int32_t detail; uint64_t uptime_ms; } record;
typedef struct { uint32_t schema,boots,unclean,next; record entries[LOG_COUNT]; } journal;
static journal history;
static nvs_handle_t nvs;
static SemaphoreHandle_t lock,log_lock;
static rec_health health;
static uint32_t max_work[REC_TASKS];
static bool ready,safe_mode,storage_ok;
static int stalled=-1;
static TaskHandle_t tasks[REC_TASKS];
uint64_t now_ms(void){return esp_timer_get_time()/1000;}
bool app_ready(void){xSemaphoreTake(lock,portMAX_DELAY);bool v=ready;xSemaphoreGive(lock);return v;}
bool app_safe(void){return safe_mode;}
void app_set_stall(int task){xSemaphoreTake(lock,portMAX_DELAY);stalled=task;xSemaphoreGive(lock);}
bool app_stalled(int task){xSemaphoreTake(lock,portMAX_DELAY);bool v=stalled==task;xSemaphoreGive(lock);return v;}
void heartbeat(unsigned task,uint32_t work_us){xSemaphoreTake(lock,portMAX_DELAY);rec_beat(&health,task,now_ms());if(work_us>max_work[task])max_work[task]=work_us;xSemaphoreGive(lock);}
static bool persist(void){return nvs_set_blob(nvs,"journal",&history,sizeof(history))==ESP_OK && nvs_commit(nvs)==ESP_OK;}
void app_planned_restart(void){xSemaphoreTake(log_lock,portMAX_DELAY);history.unclean=0;if(storage_ok&&!persist())storage_ok=false;xSemaphoreGive(log_lock);}
void fault_log(unsigned code,int detail){
 xSemaphoreTake(log_lock,portMAX_DELAY);
 record r={.boot=history.boots,.code=code,.detail=detail,.uptime_ms=now_ms()};
 history.entries[history.next++%LOG_COUNT]=r;
 static uint64_t last_noncritical;
 bool critical=code!=FAULT_SENSOR && code!=FAULT_NETWORK;
 if(critical || !last_noncritical || now_ms()-last_noncritical>=60000){
  if(storage_ok && !persist())storage_ok=false;
  if(!critical)last_noncritical=now_ms();
 }
 printf("EVENT boot=%lu code=%u detail=%d uptime_ms=%llu persistent=%d\n",(unsigned long)r.boot,code,detail,r.uptime_ms,storage_ok);
 xSemaphoreGive(log_lock);
}
void fault_dump(void){xSemaphoreTake(log_lock,portMAX_DELAY);uint32_t n=history.next<LOG_COUNT?history.next:LOG_COUNT;for(uint32_t i=0;i<n;i++){record*r=&history.entries[(history.next-n+i)%LOG_COUNT];printf("FAULT boot=%lu code=%lu detail=%ld uptime_ms=%llu\n",(unsigned long)r->boot,(unsigned long)r->code,(long)r->detail,r->uptime_ms);}xSemaphoreGive(log_lock);}
static void health_task(void *arg){
 (void)arg;ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
 bool confirmed=false,cleared=false;
 const esp_partition_t *p=esp_ota_get_running_partition();esp_ota_img_states_t state;
 bool pending=esp_ota_get_state_partition(p,&state)==ESP_OK && state==ESP_OTA_IMG_PENDING_VERIFY;
 for(;;){
  if(app_stalled(REC_TASKS)){vTaskDelay(pdMS_TO_TICKS(100));continue;}
  xSemaphoreTake(lock,portMAX_DELAY);rec_decision d=rec_evaluate(&health,now_ms());xSemaphoreGive(lock);
  xSemaphoreTake(log_lock,portMAX_DELAY);bool disk=storage_ok;xSemaphoreGive(log_lock);
  if(!disk || (pending&&safe_mode)) d=REC_FAIL;
  if(d==REC_FAIL){
   fault_log(FAULT_SELFTEST,pending);
   if(pending && esp_ota_check_rollback_is_possible()) esp_ota_mark_app_invalid_rollback_and_reboot();
   if(disk){fault_log(FAULT_TASK,stalled);esp_restart();}
   /* A storage failure cannot be repaired by reboot loops. Keep console readable,
      never authorize updates or confirm a candidate. */
   xSemaphoreTake(lock,portMAX_DELAY);ready=false;xSemaphoreGive(lock);
  } else if(d==REC_CONFIRM && !confirmed){
   esp_err_t e=esp_ota_mark_app_valid_cancel_rollback();
   if(e!=ESP_OK){fault_log(FAULT_SELFTEST,e);esp_restart();}
   confirmed=true;xSemaphoreTake(lock,portMAX_DELAY);ready=true;xSemaphoreGive(lock);
   fault_log(FAULT_READY,0);
   printf("READY app_uptime_ms=%llu slot=%s safe=%d heap_free=%lu heap_min=%lu\n",now_ms(),p->label,safe_mode,(unsigned long)esp_get_free_heap_size(),(unsigned long)esp_get_minimum_free_heap_size());
  }
  if(confirmed && !cleared && now_ms()>60000){xSemaphoreTake(log_lock,portMAX_DELAY);history.unclean=0;if(storage_ok&&!persist())storage_ok=false;xSemaphoreGive(log_lock);cleared=true;}
  static unsigned ticks; if(++ticks%10==0){
   xSemaphoreTake(lock,portMAX_DELAY);for(unsigned i=0;i<REC_TASKS;i++)printf("TASK id=%u max_work_us=%lu stack_free_bytes=%u age_ms=%llu\n",i,(unsigned long)max_work[i],(unsigned)uxTaskGetStackHighWaterMark(tasks[i]),now_ms()-health.last[i]);xSemaphoreGive(lock);
  }
  ESP_ERROR_CHECK(esp_task_wdt_reset());vTaskDelay(pdMS_TO_TICKS(500));
 }
}
void app_main(void){
 lock=xSemaphoreCreateMutex();log_lock=xSemaphoreCreateMutex();assert(lock&&log_lock);
 esp_err_t err=nvs_flash_init(); /* Never erase credentials or fault evidence automatically. */
 if(err==ESP_OK)err=nvs_open("recovery",NVS_READWRITE,&nvs);
 storage_ok=err==ESP_OK;
 if(storage_ok){size_t n=sizeof(history);err=nvs_get_blob(nvs,"journal",&history,&n);if(err==ESP_ERR_NVS_NOT_FOUND){memset(&history,0,sizeof(history));history.schema=1;}else if(err!=ESP_OK||n!=sizeof(history)||history.schema!=1)storage_ok=false;}
 history.boots++;history.unclean++;safe_mode=history.unclean>=3;
 fault_log(FAULT_BOOT,esp_reset_reason());fault_dump();
 esp_task_wdt_config_t wdt={.timeout_ms=20000,.idle_core_mask=1,.trigger_panic=true};
 ESP_ERROR_CHECK(esp_task_wdt_reconfigure(&wdt));
 uint8_t *probe=heap_caps_malloc(1024,MALLOC_CAP_8BIT);bool memory_ok=probe!=NULL;
 if(probe){memset(probe,0xa5,1024);for(unsigned i=0;i<1024;i++)if(probe[i]!=0xa5)memory_ok=false;free(probe);}
 rec_health_init(&health,now_ms(),storage_ok&&memory_ok);
 assert(xTaskCreate(sensor_task,"acquisition",4096,NULL,4,&tasks[0])==pdPASS);
 assert(xTaskCreate(network_task,"weather",8192,NULL,3,&tasks[1])==pdPASS);
 assert(xTaskCreate(update_task,"update_console",6144,NULL,4,&tasks[2])==pdPASS);
 assert(xTaskCreate(health_task,"health",4096,NULL,5,NULL)==pdPASS);
}
