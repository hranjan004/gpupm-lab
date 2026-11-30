#include "app.h"
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#include <stdatomic.h>
static atomic_bool injected;
void sensor_set_fault(bool on){atomic_store(&injected,on);}
#ifdef CONFIG_REC_SENSOR_ENABLE
static i2c_master_dev_handle_t dev;
static esp_err_t command(uint16_t c){uint8_t b[]={c>>8,c&255};return i2c_master_transmit(dev,b,2,100);}
static esp_err_t sensor_init(void){
 i2c_master_bus_handle_t bus;
 i2c_master_bus_config_t b={.i2c_port=I2C_NUM_0,.sda_io_num=7,.scl_io_num=8,.clk_source=I2C_CLK_SRC_DEFAULT,.glitch_ignore_cnt=7,.flags.enable_internal_pullup=true};
 esp_err_t e=i2c_new_master_bus(&b,&bus);if(e!=ESP_OK)return e;
 i2c_device_config_t d={.dev_addr_length=I2C_ADDR_BIT_LEN_7,.device_address=0x70,.scl_speed_hz=100000};
 e=i2c_master_bus_add_device(bus,&d,&dev);if(e!=ESP_OK)i2c_del_master_bus(bus);return e;
}
static esp_err_t sample(float*t,float*h){
 esp_err_t e=command(0x3517);vTaskDelay(pdMS_TO_TICKS(10));
 if(e==ESP_OK)e=command(0x7866);
 vTaskDelay(pdMS_TO_TICKS(20));
 uint8_t raw[6];if(e==ESP_OK)e=i2c_master_receive(dev,raw,6,100);
 esp_err_t sleep=command(0xb098);if(e==ESP_OK)e=sleep;
 if(e!=ESP_OK)return e;
 if(rec_crc8(raw,2)!=raw[2]||rec_crc8(raw+3,2)!=raw[5])return ESP_ERR_INVALID_CRC;
 *t=-45+175.0f*((raw[0]<<8)|raw[1])/65536;*h=100.0f*((raw[3]<<8)|raw[4])/65536;return ESP_OK;
}
#endif
void sensor_task(void*arg){
 (void)arg;ESP_ERROR_CHECK(esp_task_wdt_add(NULL));
 bool configured=false;
#ifdef CONFIG_REC_SENSOR_ENABLE
 configured=!app_safe()&&sensor_init()==ESP_OK;
#endif
 TickType_t last=xTaskGetTickCount();int previous=-999;
 for(;;){
  if(app_stalled(TASK_SENSOR)){vTaskDelay(pdMS_TO_TICKS(100));continue;}
  int64_t start=esp_timer_get_time();float t=0,h=0;esp_err_t e=ESP_ERR_NOT_SUPPORTED;
#ifdef CONFIG_REC_SENSOR_ENABLE
  if(configured&&!atomic_load(&injected))e=sample(&t,&h);else if(atomic_load(&injected))e=ESP_FAIL;
#endif
  if(e!=previous){fault_log(FAULT_SENSOR,e);previous=e;}
  printf("LOCAL sensor=SHTC3 configured=%d valid=%d temperature_c=%.2f humidity_pct=%.2f\n",configured,e==ESP_OK,t,h);
  heartbeat(TASK_SENSOR,esp_timer_get_time()-start);ESP_ERROR_CHECK(esp_task_wdt_reset());xTaskDelayUntil(&last,pdMS_TO_TICKS(2000));
 }
}
