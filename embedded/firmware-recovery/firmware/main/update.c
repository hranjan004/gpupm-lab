#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "mbedtls/sha256.h"
#include "sdkconfig.h"
typedef struct {esp_ota_handle_t handle;const esp_partition_t*p;mbedtls_sha256_context sha;uint8_t expected[32];bool open;} backend;
static backend flash;
static rec_update update;
static int begin(void*ctx,size_t size,const uint8_t hash[32]){
 backend*b=ctx;b->p=esp_ota_get_next_update_partition(NULL);if(!b->p)return -1;
 esp_err_t e=esp_ota_begin(b->p,OTA_WITH_SEQUENTIAL_WRITES,&b->handle);if(e!=ESP_OK)return e;
 b->open=true;memcpy(b->expected,hash,32);mbedtls_sha256_init(&b->sha);
 if(mbedtls_sha256_starts(&b->sha,0)){esp_ota_abort(b->handle);b->open=false;mbedtls_sha256_free(&b->sha);return -1;}(void)size;return 0;
}
static int write_chunk(void*ctx,const uint8_t*data,size_t n){backend*b=ctx;int e=esp_ota_write(b->handle,data,n);return e?e:mbedtls_sha256_update(&b->sha,data,n);}
static void abort_update(void*ctx){backend*b=ctx;if(b->open)esp_ota_abort(b->handle);b->open=false;mbedtls_sha256_free(&b->sha);}
static int finish(void*ctx){backend*b=ctx;uint8_t actual[32];int e=mbedtls_sha256_finish(&b->sha,actual);if(e||memcmp(actual,b->expected,32)){abort_update(b);return -1;}mbedtls_sha256_free(&b->sha);b->open=false;int result=esp_ota_end(b->handle);
 if(result)return result;
 esp_app_desc_t desc;result=esp_ota_get_partition_description(b->p,&desc);
 if(result)return result;
 return strncmp(desc.project_name,esp_app_get_description()->project_name,sizeof(desc.project_name))?ESP_ERR_INVALID_VERSION:ESP_OK;}
static int select_image(void*ctx){return esp_ota_set_boot_partition(((backend*)ctx)->p);}
static int hexval(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
static int decode(const char*s,uint8_t*out,size_t cap){size_t n=strlen(s);if(n%2||n/2>cap)return -1;for(size_t i=0;i<n/2;i++){int a=hexval(s[2*i]),b=hexval(s[2*i+1]);if(a<0||b<0)return -1;out[i]=(a<<4)|b;}return n/2;}
static bool number(const char*s,size_t*out){if(!s||!*s||*s<'0'||*s>'9')return false;errno=0;char*e;unsigned long v=strtoul(s,&e,10);if(errno||*e)return false;*out=v;return true;}
static void command(char*line){
 char *save,*cmd=strtok_r(line," ",&save);if(!cmd)return;
 char*a=strtok_r(NULL," ",&save),*b=strtok_r(NULL," ",&save),*extra=strtok_r(NULL," ",&save);
 uint8_t data[REC_CHUNK];size_t value=0;int e=-1;
 if(!strcmp(cmd,"STATUS")&&!a){printf("OK STATUS ready=%d safe=%d active=%d selected=%d received=%u slot=%s\n",app_ready(),app_safe(),update.active,update.selected,(unsigned)update.received,esp_ota_get_running_partition()->label);return;}
 if(!strcmp(cmd,"LOGS")&&!a){fault_dump();printf("OK LOGS\n");return;}
 if(!strcmp(cmd,"ABORT")&&!a){rec_abort(&update);printf("OK ABORT\n");return;}
 if(!strcmp(cmd,"WIFI")&&a&&b&&!extra){uint8_t ssid[33]={0},pass[64]={0};int sn=decode(a,ssid,32),pn=decode(b,pass,63);if(sn>0&&pn>=0&&!memchr(ssid,0,sn)&&!memchr(pass,0,pn)){network_configure((char*)ssid,(char*)pass);memset(pass,0,sizeof(pass));return;}}
 else if(!strcmp(cmd,"BEGIN")&&a&&b&&!extra&&number(a,&value)&&decode(b,data,32)==32){const esp_partition_t*p=esp_ota_get_next_update_partition(NULL);e=rec_begin(&update,value,p?p->size:0,data,now_ms(),app_ready());}
 else if(!strcmp(cmd,"DATA")&&a&&b&&!extra&&number(a,&value)){int n=decode(b,data,sizeof(data));if(n>0)e=rec_write(&update,value,data,n,now_ms());else rec_abort(&update);}
 else if(!strcmp(cmd,"END")&&!a){e=rec_finish(&update);fault_log(FAULT_UPDATE,e);if(!e){app_planned_restart();printf("OK END rebooting\n");fflush(stdout);vTaskDelay(pdMS_TO_TICKS(200));esp_restart();}}
#ifdef CONFIG_REC_FAULT_INJECTION
 else if(!strcmp(cmd,"FAULT")&&a&&b&&!extra){if(!strcmp(a,"stall")&&number(b,&value)&&value<=REC_TASKS){fault_log(FAULT_TASK,value);app_set_stall(value);e=0;}else if(!strcmp(a,"sensor")){sensor_set_fault(!strcmp(b,"on"));e=0;}else if(!strcmp(a,"network")){network_set_outage(!strcmp(b,"on"));e=0;}else if(!strcmp(a,"reset")&&!strcmp(b,"now")){fault_log(FAULT_TASK,-1);esp_restart();}}
#endif
 if(e)printf("ERR %s %d\n",cmd,e);else printf("OK %s %u\n",cmd,(unsigned)update.received);
}
void update_task(void*arg){
 (void)arg;ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
 /* Existing lab log identifies UART0 console on GPIO20/21. No pin remapping. */
 #ifdef CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
 usb_serial_jtag_driver_config_t usb=USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
 ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
#else
 ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0,2048,0,0,NULL,0));
#endif
 rec_update_init(&update,(rec_backend){begin,write_chunk,finish,select_image,abort_update},&flash);
 char line[600];size_t used=0;bool overflow=false;uint64_t line_start=0;
 for(;;){
  if(app_stalled(TASK_CONSOLE)){vTaskDelay(pdMS_TO_TICKS(100));continue;}
  int64_t start=esp_timer_get_time();uint8_t input[128];int n;
#ifdef CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
  n=usb_serial_jtag_read_bytes(input,sizeof(input),pdMS_TO_TICKS(20));
#else
  n=uart_read_bytes(UART_NUM_0,input,sizeof(input),pdMS_TO_TICKS(20));
#endif
  if(rec_expire(&update,now_ms())){fault_log(FAULT_UPDATE,-100);printf("ERR TIMEOUT\n");}
  if((used||overflow)&&now_ms()-line_start>=3000){used=0;overflow=false;rec_abort(&update);printf("ERR LINE_TIMEOUT\n");}
  for(int i=0;i<n;i++){
   char c=input[i];if(c=='\r')continue;
   if(c=='\n'){line[used]=0;if(overflow){rec_abort(&update);printf("ERR LINE\n");}else command(line);memset(line,0,sizeof(line));used=0;overflow=false;}
   else if(c<32||c>126){overflow=true;}
   else if(!overflow){if(!used)line_start=now_ms();if(used<sizeof(line)-1)line[used++]=c;else overflow=true;}
  }
  heartbeat(TASK_CONSOLE,esp_timer_get_time()-start);ESP_ERROR_CHECK(esp_task_wdt_reset());vTaskDelay(pdMS_TO_TICKS(10));
 }
}
