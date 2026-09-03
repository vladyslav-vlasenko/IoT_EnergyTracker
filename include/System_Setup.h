#pragma once
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_adc/adc_continuous.h"
#include "esp_adc/adc_cali.h"
#include "esp_wifi.h"
#include "mqtt_client.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "driver/uart.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "lwip/sockets.h"
#include "driver/temperature_sensor.h"
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_task_wdt.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include <time.h>


#define ADC_FRAME_SIZE 56
#define ADC_BUFFER_SIZE 3*ADC_FRAME_SIZE
#define ADC_REL_COEF_SCALE 60000
#define ADC_SIGNAL_MEASURE_CONDUCT BIT10
#define ADC_CHANNEL ADC_CHANNEL_5
#define ADC_SMALL_BUFFER_SIZE 100
#define MAX_WIFI_RECONNECTION_NUM 3
#define MAX_LOG_BUFFER_SIZE 800
#define MQTT_QOS 1
#define CONVEY_TIMER_DISPLAY_DATA BIT0
#define WIFI_CONNECT_SIGNAL_THERSHOLD -88
#define WIFI_SIGNAL_THERSHOLD -90
#define WIFI_REASON_LOW_RSSI_DURING_CONNECT 240
#define WIFI_REASON_CONNECTING_TO_OTHER_AP -2
#define SWITCH_AP_BUTTON_PIN GPIO_NUM_18
#define NETSTATE_BUTTON_PIN GPIO_NUM_19
#define STA_CONNECTED_LED_PIN GPIO_NUM_5
#define AP_RUN_LED_PIN GPIO_NUM_17
ESP_EVENT_DECLARE_BASE(MY_NETWORK_EVENT);


typedef struct
{
    struct LEDsensor_variables* vars;
} LEDsensor;

typedef struct NETWORK_handle_t
{
    struct NETWORK_variables* network_config;
    struct STATION_variables* wifi_sta_config;
    struct SERVER_variables* server_config;
    struct NETWORK_mqtt_variables* network_mqtt_vars;
    TaskHandle_t network_interface_operation_task;
    TaskHandle_t server_operation_task;
    TaskHandle_t switching_modes_task;
    TaskHandle_t mqtt_task;
    TaskHandle_t dns_task;
} NETWORK_handle_t;

typedef struct TIMER_handle_t
{
    struct TIMER_variables* timer_vars;
} TIMER_handle_t;

typedef struct LOGS_handle_t
{
    struct LOGS_variables* logs_vars;
    TaskHandle_t logs_task;
    TaskHandle_t logs_decode_task;
} LOGS_handle_t;

typedef struct General
{
    int active_led_blynk_counter;
    int result_led_blynk_counter;
    SemaphoreHandle_t led_counter_semaphore;
} General;

typedef struct TEMPERATURE_control_sys
{
    float temp_val; //in celcius
    SemaphoreHandle_t temp_semaphore;
    TaskHandle_t temp_control_task;
} TEMPERATURE_control_sys;

typedef struct GPIO_interface_handle_t
{
    struct BUTTON_handle_t* switch_ap_button;
    struct BUTTON_handle_t* netstate_button;
    struct MARKING_LED_handle_t* sta_connected_led;
    struct MARKING_LED_handle_t* ap_run_led;
    TaskHandle_t gpio_interface_task;
    EventGroupHandle_t gpio_interface_events;
} GPIO_interface_handle_t;


typedef struct ContextManager
{
    LEDsensor* sensor_handle;
    NETWORK_handle_t* network_handle;
    TIMER_handle_t* timer_handle;
    LOGS_handle_t* logs_handle;
    TEMPERATURE_control_sys* temp_control_handle;
    GPIO_interface_handle_t* gpio_interface_handle;
    General* general;
} ContextManager;

void new_ContextManager_handle(ContextManager* context);
void context_LEDsensor_init(ContextManager* context);
void LEDsensor_start(ContextManager* context);
void context_UARTtransmitter_init(ContextManager* context);
void context_NETWORK_init(ContextManager* context);
void NETWORK_start(ContextManager* context);
void context_TIMER_init(ContextManager* context);
void TIMER_start(ContextManager* context);
void context_LOGS_init(ContextManager* context);
void LOGS_start(ContextManager* context);
void context_TEMPERATURE_control_init(ContextManager* context);
void TEMPERATURE_control_start(ContextManager* context);
void context_GPIO_interface_init(ContextManager* context);