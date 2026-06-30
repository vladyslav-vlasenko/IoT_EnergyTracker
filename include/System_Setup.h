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
#include "driver/gptimer.h"
#include "driver/temperature_sensor.h"
#include "esp_sleep.h"

#define ADC_FRAME_SIZE 32
#define ADC_BUFFER_SIZE 3*ADC_FRAME_SIZE
#define ADC_CHANNEL ADC_CHANNEL_5
#define MAX_WIFI_RECONNECTION_NUM 3
#define MAX_LOG_BUFFER_SIZE 800
#define MQTT_QOS 1
#define CONVEY_TIMER_DISPLAY_DATA BIT0
ESP_EVENT_DECLARE_BASE(MY_NETWORK_EVENT);



typedef struct UARTmessage
{
    char text_buffer[1024];
    int size;
} UARTmessage;

typedef struct
{
    struct LEDsensor_variables* vars;
} LEDsensor;

typedef struct 
{
    struct UARTtransmiter_variables* UARTtransmitter_config; 
    UARTmessage* uart_receive_buffer;

} UARTtransmitter_handle_t;

typedef struct NETWORK_handle_t
{
    struct NETWORK_variables* network_config;
    struct SERVER_variables* server_config;
    struct NETWORK_mqtt_variables* network_mqtt_vars;
    TaskHandle_t network_task;
    TaskHandle_t mqtt_task;
    TaskHandle_t dns_task;
} NETWORK_handle_t;

typedef struct TIMER_handle_t
{
    struct TIMER_variables* convey_timer_vars;
    TaskHandle_t timer_task_handle;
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
    TaskHandle_t temp_control_task;
} TEMPERATURE_control_sys;

typedef struct ContextManager
{
    LEDsensor* sensor_handle;
    UARTtransmitter_handle_t* uart_handle;
    NETWORK_handle_t* network_handle;
    TIMER_handle_t* timer_handle;
    LOGS_handle_t* logs_handle;
    TEMPERATURE_control_sys* temp_control_handle;
    General* general;
} ContextManager;

void new_ContextManager_handle(ContextManager* context);
void context_LEDsensor_init(ContextManager* context);
void LEDsensor_start(ContextManager* context);
void context_UARTtransmitter_init(ContextManager* context);
void UARTtransmitter_start(ContextManager* context);
void context_NETWORK_init(ContextManager* context);
void NETWORK_start(ContextManager* context);
void context_TIMER_init(ContextManager* context);
void TIMER_start(ContextManager* context);
void context_LOGS_init(ContextManager* context);
void LOGS_start(ContextManager* context);
void context_TEMPERATURE_control_init(ContextManager* context);
void TEMPERATURE_control_start(ContextManager* context);
void UART_transmitter_start_entering(UARTtransmitter_handle_t* uart_transmitter_handle);
void UART_transmitter_receive(UARTtransmitter_handle_t* uart_transmitter_handle);