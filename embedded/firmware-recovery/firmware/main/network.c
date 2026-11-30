#include "app.h"
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "sdkconfig.h"
static atomic_bool connected,outage;
static _Atomic(QueueHandle_t) config_queue;
void network_set_outage(bool on){atomic_store(&outage,on);}
void network_configure(const char*ssid,const char*password){
 if(!config_queue || strlen(ssid)>32 || strlen(password)>63 || !*ssid){printf("ERR WIFI\n");return;}
 wifi_config_t c={0};memcpy(c.sta.ssid,ssid,strlen(ssid));memcpy(c.sta.password,password,strlen(password));
 if(xQueueSend(config_queue,&c,0)!=pdPASS)printf("ERR BUSY\n");else printf("OK WIFI\n");
}
static void event(void*a,esp_event_base_t b,int32_t id,void*d){(void)a;(void)d;if(b==IP_EVENT&&id==IP_EVENT_STA_GOT_IP)atomic_store(&connected,true);if(b==WIFI_EVENT&&id==WIFI_EVENT_STA_DISCONNECTED)atomic_store(&connected,false);}
static bool fetch(float*t,float*h){
 if(strncmp(CONFIG_REC_WEATHER_URL,"https://",8))return false;
 esp_http_client_config_t cfg={.url=CONFIG_REC_WEATHER_URL,.timeout_ms=1000,.crt_bundle_attach=esp_crt_bundle_attach,.disable_auto_redirect=true,.buffer_size=512};
 esp_http_client_handle_t c=esp_http_client_init(&cfg);if(!c)return false;
 char body[81];int n=0;bool ok=false;uint64_t deadline=now_ms()+5000;
 if(esp_http_client_open(c,0)==ESP_OK && esp_http_client_fetch_headers(c)>=0 && esp_http_client_get_status_code(c)==200){
  while(n<80 && now_ms()<deadline){int k=esp_http_client_read(c,body+n,80-n);if(k<0)break;if(k==0){ok=esp_http_client_is_complete_data_received(c);break;}n+=k;}
  body[n]=0;ok=ok&&rec_weather_parse(body,t,h);
 }
 esp_http_client_close(c);esp_http_client_cleanup(c);return ok;
}
void network_task(void*arg){
 (void)arg;ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
 config_queue=xQueueCreate(1,sizeof(wifi_config_t));assert(config_queue);
 ESP_ERROR_CHECK(esp_netif_init());ESP_ERROR_CHECK(esp_event_loop_create_default());assert(esp_netif_create_default_wifi_sta());
 wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();ESP_ERROR_CHECK(esp_wifi_init(&init));
 ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,event,NULL));ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,event,NULL));
 ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));ESP_ERROR_CHECK(esp_wifi_start());
 esp_sntp_config_t ntp=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");esp_netif_sntp_init(&ntp);
 uint64_t next_fetch=0,next_connect=0,last_valid=0;unsigned backoff=5;int previous=-1;float t=0,h=0;
 for(;;){
  if(app_stalled(TASK_NETWORK)){vTaskDelay(pdMS_TO_TICKS(100));continue;}
  int64_t start=esp_timer_get_time();wifi_config_t c;
  if(xQueueReceive(config_queue,&c,0)==pdPASS){esp_wifi_disconnect();esp_wifi_set_config(WIFI_IF_STA,&c);memset(&c,0,sizeof(c));next_connect=0;}
  if(!app_safe() && !atomic_load(&outage) && !atomic_load(&connected) && now_ms()>=next_connect){esp_wifi_connect();next_connect=now_ms()+10000;}
  if(now_ms()>=next_fetch){
   bool valid=!app_safe()&&!atomic_load(&outage)&&atomic_load(&connected)&&time(NULL)>1700000000&&fetch(&t,&h);
   if(valid)last_valid=now_ms();
   if((int)valid!=previous){fault_log(FAULT_NETWORK,valid?0:1);previous=valid;}
   printf("REMOTE source=wttr.in valid=%d stale=%d last_valid_ms=%llu temperature_c=%.2f humidity_pct=%.2f\n",valid,!valid,last_valid,t,h);
   if(valid){backoff=5;next_fetch=now_ms()+300000;}else{next_fetch=now_ms()+backoff*1000;backoff=backoff<160?backoff*2:300;}
  }
  heartbeat(TASK_NETWORK,esp_timer_get_time()-start);ESP_ERROR_CHECK(esp_task_wdt_reset());vTaskDelay(pdMS_TO_TICKS(500));
 }
}
